#include <metered_tau.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <tuple>

using namespace idni::tau_lang::metered;

static void check(bool good, const char* label) {
    if (!good) { std::cerr << label << '\n'; std::exit(EXIT_FAILURE); }
}

static uint32_t word(std::span<const uint8_t>& bytes) {
    check(bytes.size() >= 4, "short result word");
    uint32_t n = 0;
    for (unsigned i = 0; i < 4; ++i) n |= uint32_t(bytes[i]) << (8*i);
    bytes = bytes.subspan(4);
    return n;
}

static std::string_view field(std::span<const uint8_t>& bytes) {
    const auto size = word(bytes);
    check(bytes.size() >= size, "short result field");
    const auto* data = reinterpret_cast<const char*>(bytes.data());
    bytes = bytes.subspan(size);
    return {data, size};
}

static void finished(const receipt& r, uint64_t used) {
    check(r.completion == status::finished && r.tau_code == 0 &&
          r.value && r.used == used, "finished receipt");
}

static void stopped(const receipt& r, uint64_t used) {
    check(r.completion == status::budget && !r.value && !r.tau_code &&
          r.used == used, "budget receipt");
}

static void output(const receipt& r, std::string_view name, uint32_t time,
                   std::string_view value) {
    check(r.value.has_value(), "missing step bytes");
    std::span<const uint8_t> bytes(*r.value);
    field(bytes); // Diagnostics precede the typed outputs.
    check(word(bytes) == 1 && field(bytes) == name && word(bytes) == time &&
          field(bytes) == value && bytes.empty(), "step output");
}

static void unchanged(interpreter& i, const receipt& before) {
    constexpr uint64_t hi = 1'000'000'000;
    const auto after = i.inspect(hi);
    check(after.completion == status::finished && after.tau_code == 0 &&
          before.value && after.value == before.value &&
          after.used == before.used, "refusal changed interpreter");
}

static bool same(const receipt& a, const receipt& b) {
    return std::tie(a.completion, a.used, a.diagnostic_used, a.phase, a.why, a.site,
                    a.tau_code, a.value, a.attempts)
        == std::tie(b.completion, b.used, b.diagnostic_used, b.phase, b.why, b.site,
                    b.tau_code, b.value, b.attempts)
        && std::equal(a.trace.begin(), a.trace.end(), b.trace.begin(), b.trace.end(),
            [](const marker& x, const marker& y) {
                return x.phase == y.phase && x.used == y.used;
            })
        && std::equal(a.solvers.begin(), a.solvers.end(), b.solvers.begin(), b.solvers.end(),
            [](const solver_call& x, const solver_call& y) {
                return std::tie(x.operation, x.source, x.outputs, x.charged_before, x.used,
                                x.completion, x.answer_sha)
                    == std::tie(y.operation, y.source, y.outputs, y.charged_before, y.used,
                                y.completion, y.answer_sha);
            });
}

// Four independent interpreters, each with its own first step. Charge
// preparation and destruction once per batch, including the first pair.
static void compare(const engine& tau, std::string_view name, std::string_view source,
                    std::span<const input> inputs) {
    using clock = std::chrono::steady_clock;
    constexpr uint64_t hi = 1'000'000'000;
    auto run = [&](bool reuse, std::array<receipt, 8>& reports) {
        auto start = clock::now();
        {
            preparation p;
            if (reuse) {
                p = tau.prepare(source, hi);
                check(p.value.has_value(), "benchmark preparation");
            }
            for (size_t i = 0; i < reports.size(); i += 2) {
                auto a = reuse ? tau.instantiate(*p.value, hi) : tau.get_interpreter(source, hi);
                check(a.value.has_value(), "benchmark build");
                reports[i] = std::move(a.report);
                reports[i+1] = a.value->step(inputs, hi);
                check(reports[i+1].completion == status::finished && reports[i+1].tau_code == 0,
                      "benchmark step");
            }
        }
        return std::chrono::duration_cast<std::chrono::nanoseconds>(clock::now() - start).count();
    };
    for (int i = 0; i < 8; ++i) {
        std::array<receipt, 8> a, b;
        auto first = run(i % 2 != 0, a);
        auto second = run(i % 2 == 0, b);
        check(std::equal(a.begin(), a.end(), b.begin(), same), "different batch receipts");
        if (i % 2) std::swap(first, second);
        std::cout << name << ',' << i << ',' << first << ',' << second << std::endl;
    }
}

int main(int argc, char** argv) {
    const bool benchmark = argc == 3 && std::string_view(argv[2]) == "--benchmark";
    if (argc != 2 && !benchmark) {
        std::cerr << "Usage: tau-metered-replay IMAGE_DIRECTORY [--benchmark]\n";
        return 2;
    }
    try {
        engine invalid_images(std::filesystem::path(argv[1]) / "tau.raw.wasm");
        const auto bad_profile = invalid_images.get_interpreter("o1[t]:sbf = 1.", 1);
        check(bad_profile.report.completion == status::operational &&
              bad_profile.report.phase == "profile" && bad_profile.report.used == 0 &&
              !bad_profile.report.value && !bad_profile.value, "invalid profile report");
        const engine tau(argv[1]);
        constexpr uint64_t hi = 1'000'000'000;
        constexpr auto temporal = "(i1[t]:qlt > {0}:qlt) until ({0}:qlt < o1[t]:qlt).";
        {
            auto bootstrap = tau.get_interpreter(temporal, 0);
            stopped(bootstrap.report, 0);
            check(!bootstrap.value, "bootstrap published an interpreter");
            auto child = tau.get_interpreter(temporal, 162'367'194);
            stopped(child.report, 162'367'194);
            check(!child.value && child.report.phase == "spot" &&
                  !child.report.solvers.empty() &&
                  child.report.solvers.back().completion == status::budget,
                  "Spot cap is not a charged refusal");
            auto publish = tau.get_interpreter(temporal, 196'038'036);
            stopped(publish.report, 196'038'036);
            check(!publish.value && publish.report.phase == "publish", "admission cap");
            auto a = tau.get_interpreter(temporal, 196'038'037);
            finished(a.report, 196'038'037);
            check(a.value.has_value(), "missing temporal interpreter");
            auto& i = *a.value;
            const auto before = i.inspect(hi);
            stopped(i.step({}, 4'079'684), 4'079'684);
            unchanged(i, before);
            const auto s = i.step({}, 4'079'685);
            finished(s, 4'079'685);
            output(s, "o1", 0, "1");
        }
        {
            const std::string digits(95, '0');
            const std::string source =
                "((o5[t]:bv[384] + i2[t]:bv[384]) = { #x" + digits + "1 }:bv[384]).";
            constexpr uint64_t cost = 199'694'636;
            auto refused = tau.prepare(source, 0);
            stopped(refused.report, 0);
            check(!refused.value, "refused preparation produced a handle");
            auto p = tau.prepare(source, cost);
            finished(p.report, cost);
            check(p.value.has_value(), "missing prepared rule");
            check(invalid_images.instantiate(*p.value, hi).report.completion == status::invalid,
                  "foreign engine accepted a handle");
            const uint64_t end = cost - 2 - (p.report.value->size() + 31) / 32;
            p.report.value->clear(); // The handle must own its receipt.
            for (uint64_t cap : {uint64_t(0), end-1, end, end+1, cost-2, cost-1, cost, hi}) {
                auto expected = tau.get_interpreter(source, cap);
                auto got = tau.instantiate(*p.value, cap);
                check(same(expected.report, got.report) &&
                      expected.value.has_value() == got.value.has_value(), "build cutoff");
            }
            auto a = tau.instantiate(*p.value, cost);
            auto sibling = tau.instantiate(*p.value, hi);
            p.value.reset();
            check(sibling.value.has_value(), "missing sibling");
            const auto initial = sibling.value->inspect(hi);
            finished(a.report, 199'694'636);
            check(a.value.has_value(), "missing bit-vector interpreter");
            const std::array in{input{"i2", 0, "{ #x" + digits + "2 }:bv[384]"}};
            stopped(a.value->step(in, 51'639'466), 51'639'466);
            unchanged(*a.value, initial);
            const auto s = a.value->step(in, 51'639'467);
            unchanged(*sibling.value, initial);
            check(same(s, sibling.value->step(in, hi)), "independent first steps");
            finished(s, 51'639'467);
            output(s, "o5", 0,
                   "3940200619639447921227904010014361380507973927046544666794829"
                   "3404245721771497210611414266254884915640806627990306815");
        }
        for (const auto [update, cost, accepted, next] : std::array{
                 std::tuple{"G (o1[t]:qlt = i1[t-1]:qlt)", 197'025'898ULL, 1U, 11'419'558ULL},
                 std::tuple{"F", 10'898'428ULL, 0U, 5'048'395ULL}}) {
            auto a = tau.get_interpreter("G (o1[t]:qlt = i1[t]:qlt).", 140'961'755);
            finished(a.report, 140'961'755);
            check(a.value.has_value(), "missing update interpreter");
            auto& i = *a.value;
            const std::array first{input{"i1", 0, "{1}:qlt"}};
            const std::array second{input{"i1", 1, "{2}:qlt"}};
            finished(i.step(first, 4'933'590), 4'933'590);
            const auto before = i.inspect(hi);
            stopped(i.update(update, cost - 1), cost - 1);
            unchanged(i, before);
            const auto u = i.update(update, cost);
            finished(u, cost);
            std::span<const uint8_t> bytes(*u.value);
            field(bytes);
            check(word(bytes) == accepted && bytes.empty(), "update decision");
            if (!accepted) unchanged(i, before);
            const auto s = i.step(second, next);
            finished(s, next);
            output(s, "o1", 1, "2");
        }
        std::cerr << "Pinned profile replay passed: Spot, BV384, prepared starts, caps and rollback\n";
        if (benchmark) {
            std::cout << "case,pair,ordinary_ns,prepared_ns\n";
            compare(tau, "simple", "o1[t]:sbf = 1.", {});
            compare(tau, "qlt", "G (o1[t]:qlt = i1[t]:qlt).",
                    std::array{input{"i1", 0, "{1}:qlt"}});
            compare(tau, "temporal", temporal, {});
            const std::string digits(95, '0');
            compare(tau, "bv384", "((o5[t]:bv[384] + i2[t]:bv[384]) = { #x" +
                    digits + "9 }:bv[384]).", std::array{input{"i2", 0, "{ #x" + digits + "d }:bv[384]"}});
        }
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
