// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md
// Closed, non-interactive, file-output transactions only. The Tau engine
// and this front end share the assignment compiler and row evaluator.
#include "functional_bv_program.h"
#include <array>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <string>
#include <string_view>
#include <sys/stat.h>
#include <tuple>
#include <unistd.h>
#include <utility>
extern char **environ;
namespace idni::tau_lang::functional_bv_detail {
using view = std::string_view;
struct binding {
	std::string path;
	index id;
	std::vector<word> data;
	std::string result;
};
struct batch {
	program plan;
	std::vector<binding> inputs, outputs;
	unsigned width = 0;
	std::map<view, index> names, literals;
	std::set<view> paths;
	std::map<std::tuple<op,index,index>,index> ids;
	std::vector<unsigned> depths{0};
	defined assigned, used;
	view s;
	size_t fuel = 4*node_limit;

	bool take(view token) {
		while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
		if (!s.starts_with(token)) return false;
		s.remove_prefix(token.size());
		return true;
	}
	view digits(bool hex = false) {
		size_t n = s.find_first_not_of(hex ? "0123456789abcdefABCDEF" : "0123456789");
		if (n == view::npos) n = s.size();
		auto v = s.substr(0,n);
		s.remove_prefix(n);
		return v;
	}
	view stream() {
		if (s.empty() || (s.front() != 'i' && s.front() != 'o')) return {};
		auto start = s;
		s.remove_prefix(1);
		auto n = digits();
		if (n.empty() || n.front() == '0' || n.size() > 4) return {};
		return start.substr(0,n.size()+1);
	}
	bool bits() {
		auto n = digits();
		if (n.empty() || n.size()>3 || n.front()=='0' || !take("]")) return false;
		unsigned w=0;
		for (char x:n) w = w*10+static_cast<unsigned>(x-'0');
		if (w>256 || (width && w!=width)) return false;
		width=w;
		return true;
	}
	index append(expr e, unsigned depth) {
		if (plan.nodes.size()>=node_limit || depth>depth_limit/2) return 0;
		depths.push_back(depth);
		plan.nodes.push_back(std::move(e));
		return static_cast<index>(plan.nodes.size()-1);
	}
	bool declare() {
		auto name=stream();
		if (name.empty() || names.contains(name) || names.size()>=stream_limit ||
			!take(": bv[") || !bits()) return false;
		bool in=name.front()=='i';
		if (!take(in ? ":= in file(\"" : ":= out file(\"") || !s.ends_with("\")")) return false;
		auto path=s.substr(0,s.size()-2);
		if (path.empty() || path.size()>4096 || path.front()!='/' || path.find_first_not_of(
			"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_./-")!=view::npos
			|| !paths.insert(path).second) return false;
		index slot=static_cast<index>(names.size());
		expr e{in ? op::input : op::output,slot};
		if (!in) { assigned.set(slot); e.reads.set(slot); }
		index id=append(std::move(e),1);
		if (!id) return false;
		names.emplace(name,id);
		(in ? inputs : outputs).push_back({std::string(path),id,{},{}});
		return true;
	}
	index node(op k,index a,index b=0) {
		bool unary=k==op::neg;
		if (!a || (!unary && !b)) return 0;
		auto& v=plan.nodes;
		if ((v[a].kind>=op::eq)!=(k>=op::neg) ||
			(!unary && (v[b].kind>=op::eq)!=(k>=op::neg))) return 0;
		auto key=std::make_tuple(k,a,b);
		if (auto it=ids.find(key);it!=ids.end()) return it->second;
		return ids[key]=append({k,a,b,v[a].reads | v[b].reads},1+std::max(depths[a],depths[b]));
	}
	index atom(unsigned depth) {
		if (depth>depth_limit || !fuel) return 0;
		--fuel;
		if (take("(")) {
			auto a=formula(depth+1);
			return a && take(")") ? a : 0;
		}
		if (take("min(")) {
			auto a=formula(depth+1);
			if (!a || !take(",")) return 0;
			auto b=formula(depth+1);
			return b && take(")") ? node(op::min,a,b) : 0;
		}
		if (take("{")) {
			if (!take("#x")) return 0;
			auto hex=digits(true);
			if (hex.empty() || hex.size()*4!=width || !take("}") || !take(":bv[") || !bits()) return 0;
			if (auto it=literals.find(hex);it!=literals.end()) return it->second;
			expr e{op::literal};
			if (e.value.set_str(std::string(hex),16)!=0) return 0;
			return literals[hex]=append(std::move(e),1);
		}
		auto name=stream();
		auto it=names.find(name);
		if (it==names.end() || !s.starts_with("[t]")) return 0;
		s.remove_prefix(3);
		if (!take(":bv[") || !bits()) return 0;
		used.set(plan.nodes[it->second].a);
		return it->second;
	}
	index product(unsigned depth) {
		auto a=atom(depth);
		if (a && take("*")) return node(op::mul,a,atom(depth));
		if (a && take("/")) return node(op::div,a,atom(depth));
		return a;
	}
	index sum(unsigned depth) {
		auto a=product(depth);
		while (a) {
			if (take("+")) a=node(op::add,a,product(depth));
			else if (!s.starts_with("->") && take("-")) a=node(op::sub,a,product(depth));
			else break;
		}
		return a;
	}
	index comparison(unsigned depth) {
		if (depth>depth_limit) return 0;
		if (take("!")) {
			if (!s.starts_with("(") && !s.starts_with("!")) return 0;
			return node(op::neg,s.starts_with("!") ? comparison(depth+1) : atom(depth+1));
		}
		auto a=sum(depth);
		if (!a) return 0;
		for (auto [token,k]:{std::pair{"!=",op::ne},{"<=",op::le},{">=",op::ge},
			{"=",op::eq},{"<",op::lt},{">",op::gt}})
			if (take(token)) return node(k,a,sum(depth));
		return a;
	}
	index formula(unsigned depth) {
		auto a=comparison(depth);
		if (!a) return 0;
		if (take("->")) return node(op::imply,a,comparison(depth));
		for (auto [token,k]:{std::pair{"&&",op::both},{"||",op::either}}) {
			if (!take(token)) continue;
			std::vector<index> args{a};
			do {
				if (args.size()>stream_limit) return 0;
				auto b=comparison(depth);
				if (!b) return 0;
				args.push_back(b);
			} while (take(token));
			a=args.back();
			for (size_t i=args.size()-1;i>0;--i) a=node(k,args[i-1],a);
			break;
		}
		return a;
	}
	bool compile(view script) {
		bool done=false;
		while (!script.empty()) {
			size_t end=script.find('\n');
			if (end==view::npos || end>262144) return false;
			s=script.substr(0,end);
			script.remove_prefix(end+1);
			if (s.empty() || s.starts_with('#')) continue;
			if (done) return false;
			if (s=="q" && plan.root) done=true;
			else if (plan.root) return false;
			else if (s.starts_with("r (")) {
				if (inputs.empty() || outputs.empty() || inputs.size()>16) return false;
				s.remove_prefix(2);
				plan.mask=(word(1)<<width)-1;
				plan.root=atom(0);
				if (!plan.root || !s.empty() || plan.nodes[plan.root].kind<op::eq
					|| used.count()!=names.size()) return false;
			} else if (!declare()) return false;
		}
		defined seen;
		return done && compiler{plan}.walk(plan.root,seen,{}) && seen==assigned && observes_inputs();
	}
	// Tau may stop after a single output if simplification drops the last
	// input. Show that each requested stream can affect an output by finding
	// two rows differing in just that stream. Failure to find a pair declines
	// compilation. The probes do not establish the arithmetic identities.
	bool observes_inputs() const {
		if (inputs.empty() || inputs.size() > 16) return false;
		size_t work = 1u << 20;
		defined needed;
		for (size_t i = 0; i < inputs.size(); ++i) needed.set(i);
		auto compute = [&](const std::vector<word>& in, std::vector<word>& out) {
			if (work < plan.nodes.size()) return false;
			work -= plan.nodes.size();
			program::frame row(plan);
			for (size_t j = 0; j < inputs.size(); ++j) row.values[inputs[j].id] = in[j];
			if (!row.run()) return false;
			for (auto& o : outputs) out.push_back(row.values[o.id]);
			return true;
		};
		std::vector<word> probes{1, 0, plan.mask, word(2) & plan.mask, plan.mask >> (width / 2)};
		// A second, independent perturbation can expose a dependency
		// behind a guard comparing two otherwise equal streams.
		for (size_t m = 0; m <= inputs.size(); ++m)
		for (const word& fill : probes) {
			for (size_t k = 0; k <= inputs.size(); ++k) {
				std::vector<word> args(inputs.size(), fill);
				if (k) args[k-1] = fill == 0 ? 1 : 0;
				if (m) args[m-1] = plan.mask;
				std::vector<word> first;
				if (!compute(args, first)) return false;
				for (size_t j = 0; j < inputs.size(); ++j) {
					if (!needed[j]) continue;
					word saved = args[j];
					for (const word& x : probes) {
						if (x == saved) continue;
						args[j] = x;
						std::vector<word> second;
						if (!compute(args, second)) return false;
						if (first != second) {
							needed.reset(j);
							break;
						}
					}
					args[j] = saved;
				}
				if (needed.none()) return true;
			}
		}
		return false;
	}


	bool evaluate() {
		size_t count=0;
		for (const auto& b:outputs) {
			struct stat st{};
			if (::lstat(b.path.c_str(),&st)==0 || errno!=ENOENT) return false;
		}
		for (auto& b:inputs) {
			struct stat st{};
			if (::lstat(b.path.c_str(),&st) || !S_ISREG(st.st_mode) ||
				st.st_size<=0 || st.st_size>1000000) return false;
			int fd=::open(b.path.c_str(),O_RDONLY|O_NONBLOCK|O_NOFOLLOW|O_CLOEXEC);
			if (fd<0) return false;
			FILE* file=::fdopen(fd,"r");
			if (!file) { ::close(fd); return false; }
			char line[96];
			bool ok=true;
			while (std::fgets(line,sizeof line,file)) {
				view x=line;
				if (x.empty() || x.back()!='\n' || b.data.size()>=10000) { ok=false;break; }
				x.remove_suffix(1);
				if (x.empty() || x.size()>78 || (x.front()=='0' && x.size()!=1) ||
					x.find_first_not_of("0123456789")!=view::npos) { ok=false;break; }
				word n;
				if (n.set_str(std::string(x),10)!=0 || n>plan.mask) {ok=false;break;}
				b.data.push_back(std::move(n));
			}
			bool eof=std::feof(file) && !std::ferror(file);
			if (std::fclose(file) || !ok || !eof || b.data.empty()) return false;
			if (!count) count=b.data.size();
			if (count!=b.data.size()) return false;
		}
		if (count*plan.nodes.size()>50000000 || count*outputs.size()>250000) return false;
		for (size_t i=0;i<count;++i) {
			program::frame row(plan);
			for (const auto& b:inputs) row.values[b.id]=b.data[i];
			if (!row.run()) return false;
			for (auto& b:outputs) {
				b.result+=row.values[b.id].get_str();
				b.result+='\n';
			}
		}
		return true;
	}
	// After publication starts there is no second interpretation or replay.
	// Consumers must accept the output set only after a zero exit status.
	bool publish() const {
		for (const auto& b:outputs) {
			int fd=::open(b.path.c_str(),O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
			if (fd<0) return false;
			view remaining=b.result;
			while (!remaining.empty()) {
				ssize_t n=::write(fd,remaining.data(),remaining.size());
				if (n<0 && errno==EINTR) continue;
				if (n<=0) break;
				remaining.remove_prefix(static_cast<size_t>(n));
			}
			if (::close(fd) || !remaining.empty()) return false;
		}
		return true;
	}
};

// Recognize the finite file mode only. Unexpected options and environment
// overrides belong to the CLI. Never read an interactive session ahead.
static bool eligible(int argc,char** argv) {
	if (::isatty(STDIN_FILENO) || argc%2==0) return false;
	for (char **env=environ;*env;++env) {
		view k=*env;
		if (k.starts_with("TAU_") && !k.starts_with("TAU_SPOT_BIN=")
			&& !k.starts_with("TAU_SHARED_PREFIX=")) return false;
	}
	std::set<view> keys;
	for (int j=1;j<argc;j+=2) {
		view k=argv[j],v=argv[j+1];
		if (!keys.insert(k).second) return false;
		if (k=="--severity" && v=="error") continue;
		if (k=="--charvar" && v=="false") continue;
		if (k=="--functional-steps" && v=="true") continue;
		return false;
	}
	return keys.contains("--severity") && keys.contains("--charvar") && keys.contains("--functional-steps");
}

static int solver(int argc,char** argv,bool trace) {
	if (trace) std::fputs("batch: ordinary Tau\n",stderr);
	std::vector<char*> args(argv,argv+argc);
	char off[]="false";
	args.push_back(const_cast<char*>("--functional-steps"));
	args.push_back(off);
	args.push_back(nullptr);
	::execv(argv[0],args.data());
	std::perror("cannot start Tau");
	return 126;
}

int dispatch(int argc,char** argv) {
	bool trace=argc>1 && view(argv[1])=="--trace-route";
	if (trace) { --argc; ++argv; }
	if (argc<2 || argv[1][0]!='/') {
		std::fputs("usage: tau-file-batch [--trace-route] /absolute/path/to/tau [options]\n",stderr);
		return 2;
	}
	--argc; ++argv;
	if (!eligible(argc,argv)) return solver(argc,argv,trace);
	FILE* original=std::tmpfile();
	if (!original) return solver(argc,argv,trace);
	std::string script;
	std::array<char,8192> block{};
	bool fits=true;
	for (;;) {
		auto n=std::fread(block.data(),1,block.size(),stdin);
		if (n && std::fwrite(block.data(),1,n,original)!=n) { std::fclose(original); return 2; }
		if (script.size()+n>1u<<20) fits=false;
		if (fits) script.append(block.data(),n);
		if (n<block.size()) break;
	}
	if (std::ferror(stdin) || std::fflush(original)) {std::fclose(original);return 2;}
	batch b;
	if (fits && script.find('\0')==std::string::npos && b.compile(script) && b.evaluate()) {
		std::fclose(original);
		if (trace) std::fputs("batch: compiled\n",stderr);
		return b.publish() ? 0 : 2;
	}
	if (::lseek(::fileno(original),0,SEEK_SET)<0 || ::dup2(::fileno(original),STDIN_FILENO)<0) {
		std::fclose(original);return 2;
	}
	std::fclose(original);
	return solver(argc,argv,trace);
}
} // namespace idni::tau_lang::functional_bv_detail

int main(int argc,char** argv) {
	return idni::tau_lang::functional_bv_detail::dispatch(argc,argv);
}
