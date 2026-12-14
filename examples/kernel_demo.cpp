// Two ways into the same grid cell can have different final Arc costs.
// The distances below are computed by the original o27 BandSolver.
#include "c100_band.hpp"

#include <array>
#include <charconv>
#include <iostream>
#include <functional>
#include <numeric>
#include <queue>
#include <string_view>
#include <tuple>

namespace {
constexpr int radius = 3;
constexpr unsigned hubs = 160; // Fixed layout of the SRB kernel.
constexpr unsigned start = hubs;
constexpr unsigned north_b = 0, east_b = 1, north_a = 2;
constexpr unsigned unreachable = 0xffff;
constexpr int side = 2 * radius + 1;

// Each edge contracts one local Arc and its forced inter-cell Net.
// Only three of the 160 hub slots are connected in this teaching graph.
c100::CoreGraph example_graph() {
    c100::CoreGraph g;
    g.n_hub = hubs;
    g.n_src = hubs + 1;
    g.n_tgt = 1;
    g.src_of_hub.resize(hubs);
    std::iota(g.src_of_hub.begin(), g.src_of_hub.end(), 0);
    g.hub_of_src = g.src_of_hub;
    g.hub_of_src.push_back(unreachable); // A_BQ1 is a local source.
    g.edge_begin.push_back(0);
    for (unsigned u = 0; u < g.n_src; ++u) {
        if (u == start) {
            g.edges.push_back({north_b, 0, 1, 74});
            g.edges.push_back({east_b, 1, 0, 72});
        } else if (u == north_b) {
            g.edges.push_back({east_b, 1, 0, 53});
        } else if (u == east_b) {
            g.edges.push_back({north_a, 0, 1, 57});
            g.edges.push_back({north_b, 0, 1, 58});
        }
        g.edge_begin.push_back(g.edges.size());
    }
    return g;
}

unsigned distance(const c100::BandSolver& solver, unsigned hub, int x, int y) {
    return solver.row(hub, y)[x + radius];
}

struct Route {
    const char* port;
    unsigned arrival, last;
    unsigned cost() const { return arrival + last; }
};

std::array<Route, 3> routes(const c100::BandSolver& solver, unsigned last) {
    return {{{"ISEB[1]", distance(solver, east_b, 1, 1), 71},
             {"ISNA[1]", distance(solver, north_a, 1, 1), last},
             {"ISNB[1]", distance(solver, north_b, 1, 1), 68}}};
}

unsigned best(const std::array<Route, 3>& r) {
    return std::min({r[0].cost(), r[1].cost(), r[2].cost()});
}

// Independent scalar reference on the expanded (x, y, hub) graph.
int index(unsigned h, int x, int y) {
    return (h * side + (y + radius)) * side + (x + radius);
}

std::vector<unsigned> dijkstra(const c100::CoreGraph& g, unsigned source) {
    using Entry = std::tuple<unsigned, unsigned, int, int>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> q;
    std::vector<unsigned> d(g.n_src * side * side, unreachable);
    d[index(source, 0, 0)] = 0;
    q.emplace(0, source, 0, 0);
    while (!q.empty()) {
        const auto [cost, u, x, y] = q.top();
        q.pop();
        if (cost != d[index(u, x, y)]) continue;
        for (auto i = g.edge_begin[u]; i != g.edge_begin[u + 1]; ++i) {
            const auto& edge = g.edges[i];
            const int xx = x + edge.dx, yy = y + edge.dy;
            if (std::abs(xx) > radius || std::abs(yy) > radius) continue;
            auto& prev = d[index(edge.hub, xx, yy)];
            if (cost + edge.w < prev) {
                prev = cost + edge.w;
                q.emplace(prev, edge.hub, xx, yy);
            }
        }
    }
    return d;
}

void self_test(const c100::CoreGraph& g, c100::BandSolver& solver) {
    std::size_t checks = 0;
    for (unsigned source : {north_b, east_b, north_a, start}) {
        solver.solve(source);
        const auto d = dijkstra(g, source);
        for (unsigned h = 0; h < hubs; ++h) {
            for (int y = -radius; y <= radius; ++y) {
                for (int x = -radius; x <= radius; ++x) {
                    if (distance(solver, h, x, y) != d[index(h, x, y)])
                        throw std::runtime_error("BandSolver and Dijkstra disagree");
                    ++checks;
                }
            }
        }
    }
    const auto r = routes(solver, 68);
    if (r[0].arrival != 127 || r[1].arrival != 129 || r[2].arrival != 130 ||
        best(r) != 197 || best(routes(solver, 69)) != 198 ||
        best(routes(solver, 70)) != 198)
        throw std::runtime_error("terminal Arc regression");
    std::cout << "PASS  " << solver.path_name() << "  " << checks
              << " distances + 3 terminal cases\n";
}
} // namespace

int main(int argc, char** argv) try {
    unsigned last = 68;
    const bool test = argc == 2 && std::string_view(argv[1]) == "--self-test";
    if (argc == 3 && std::string_view(argv[1]) == "--last-arc") {
        const std::string_view arg(argv[2]);
        const auto end = arg.data() + arg.size();
        const auto [ptr, err] = std::from_chars(arg.data(), end, last);
        if (err != std::errc() || ptr != end || last < 1 || last > 10000)
            throw std::invalid_argument("use an integer in [1, 10000] ps");
    } else if (argc != 1 && !test) {
        throw std::invalid_argument("usage: kernel-demo [--self-test | --last-arc PS]");
    }
    const auto graph = example_graph();
    c100::BandSolver solver(graph, radius, radius, 0, 0);
    if (test) {
        self_test(graph, solver);
        return 0;
    }
    solver.solve(start);
    const auto r = routes(solver, last);
    std::cout << "A_BQ1 (0,0) -> A_A3 (1,1)  |  " << solver.path_name() << '\n';
    for (auto entry : r)
        std::cout << entry.port << "   " << entry.arrival << " + " << entry.last
                  << " = " << entry.cost() << " ps"
                  << (entry.cost() == best(r) ? "  *" : "") << '\n';
    std::cout << "K = " << best(r) << " ps\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
