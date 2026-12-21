// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include <array>
#include <cstdint>
#include <cstdlib>
#include <iostream>

template<int n, int m, int w>
struct experiment {
	static constexpr unsigned q = 1u << w, mask = q-1;
	static constexpr unsigned V = 1u << (n*w), U = 1u << (m*w);
	using vec = std::array<unsigned,n>;
	using matrix = std::array<vec,n>;
	using block = std::array<vec,m>;
	struct outcome { int tick; int column; };
	static constexpr int ok = -1, silent = -1;
	static vec decode(unsigned x) {
		vec a{};
		for (unsigned& t: a) {t=x&mask; x>>=w;}
		return a;
	}
	static unsigned dot(const vec& x, const vec& y) {
		unsigned total = 0;
		for(int i=0;i<n;++i) total+=x[i]*y[i];
		return total&mask;
	}
	// A and B are lists of columns. No reachable-state information is used here.
	static outcome test(const matrix& A,const block& B,const vec& c,const vec& x,
						vec row,unsigned k) {
		if(dot(row,x)!=k) return {0,silent};
		vec d=c;
		for(int i=0;i<n;++i){
			for(int j=0;j<n;++j) d[i]+=A[j][i]*x[j];
			d[i]=(d[i]-x[i])&mask;
		}
		for(int tick=1;tick<=n;++tick) {
			if(dot(row,d)) return {tick,silent};
			for(int j=0;j<m;++j) if(dot(row,B[j])) return {tick,j};
			vec next{};
			for(int j=0;j<n;++j) next[j]=dot(row,A[j]);
			row=next;
		}
		return {ok,silent};
	}
	// The oracle evaluates concrete transitions on packed states and all packed inputs.
	// Each matrix entry is read directly from the enumeration number.
	static unsigned next(unsigned x,unsigned u,unsigned a,unsigned b,unsigned c) {
		unsigned next_x=0;
		for(int i=0;i<n;++i) {
			unsigned value=(c>>(w*i))&mask;
			for(int j=0;j<n;++j)
				value+=((x>>(w*j))&mask)*((a>>(w*(i+j*n)))&mask);
			for(int j=0;j<m;++j)
				value+=((u>>(w*j))&mask)*((b>>(w*(i+j*n)))&mask);
			next_x|=(value&mask)<<(w*i);
		}
		return next_x;
	}
	static unsigned observe(unsigned row,unsigned x) {
		unsigned y=0;
		while(row) {y+=(row%q)*(x%q);row/=q; x/=q;}
		return y%q;
	}
	static void run() {
		std::uint64_t initial=0, holds=0, zero=0, impulse=0, last=0;
		for(unsigned a=0;a<(1u<<(n*n*w));++a) {
			matrix A;
			for(int i=0;i<n;++i) A[i]=decode(a>>(i*n*w));
			for(unsigned b=0;b<(1u<<(m*n*w));++b) {
				block B;
				for(int i=0;i<m;++i) B[i]=decode(b>>(i*n*w));
				for(unsigned c=0;c<V;++c) {
					unsigned table[V][U];
					for(unsigned x=0;x<V;++x) for(unsigned u=0;u<U;++u)
						table[x][u]=next(x,u,a,b,c);
					for(unsigned start=0;start<V;++start) {
						int dist[V];
						for(int& t:dist)t=-1;
						unsigned order[V], head=0, tail=0;
						order[tail++]=start; dist[start]=0;
						while(head!=tail) {
							unsigned x=order[head++];
							for(unsigned y: table[x]) if(dist[y]<0) {
								order[tail++]=y; dist[y]=dist[x]+1;
							}
						}
						for(unsigned row=0;row<V;++row) for(unsigned k=0;k<q;++k) {
							int earliest=-1;
							for(unsigned p=0;p<tail;++p) if(observe(row,order[p])!=k) {
								earliest=dist[order[p]]; break;
							}
							auto r=test(A,B,decode(c),decode(start),decode(row),k);
							if(r.tick!=earliest){std::cerr<<"wrong verdict or horizon\n";std::abort();}
							if(r.tick>=0){
								unsigned x=start;
								for(int t=1;t<=r.tick;++t) {
									unsigned u=(t==1 && r.column>=0)?1u<<(w*r.column):0;
									x=table[x][u];
								}
								if(observe(row,x)==k){std::cerr<<"invalid witness\n";std::abort();}
								if(r.tick==0)++initial;
								else if(r.column<0)++zero;
								else ++impulse;
								if(r.tick==n)++last;
							} else ++holds;
						}
					}
				}
			}
		}
		std::cout<<n<<','<<m<<','<<w<<','<<(initial+holds+zero+impulse)<<','
				 <<initial<<','<<holds<<','<<zero<<','<<impulse<<','<<last<<'\n';
	}
};
int main(){
	std::cout<<"state_words,input_words,width,queries,initial_fail,holds,zero_witness,pulse_witness,first_failure_at_n\n";
	experiment<1,1,1>::run();
	experiment<1,2,2>::run();
	experiment<1,1,3>::run();
	experiment<2,1,1>::run();
	experiment<2,2,1>::run();
	experiment<2,1,2>::run();
	experiment<3,1,1>::run();
	experiment<3,2,1>::run();
}
