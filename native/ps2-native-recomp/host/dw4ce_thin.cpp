// Dynasty Warriors 4 Complete Edition: copies of a person's model with fewer triangles (see dw4ce_thin.hpp for how the game stores one).
//
// The usual way: of all edges the one is taken whose loss changes the shape least, one end is moved onto the other, and again until few enough triangles
// are left. A corner always moves onto one that is there already, so it takes over texture place, normal and bones as they are and the model
// moves like the full one. Where the texture has a seam both sides must find a partner, or the edge stays. The measure of the change is the
// sum of the squared distances to the planes of the triangles that met there (Garland and Heckbert's quadrics).

#include "dw4ce_thin.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <queue>
#include <string>
#include <string_view>

namespace dw4ce::thin {

namespace {

constexpr int kMostBones = 4;

struct Vec {
    float x = 0, y = 0, z = 0;
    Vec operator-(const Vec &o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec operator+(const Vec &o) const { return {x + o.x, y + o.y, z + o.z}; }
};
float dot(const Vec &a, const Vec &b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec cross(const Vec &a, const Vec &b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

struct Quadric {
    double a[10] = {};  // xx xy xz xw yy yz yw zz zw ww
    void plane(const Vec &n, float d, double weight) {
        const double p[4] = {n.x, n.y, n.z, d};
        for (int i = 0, k = 0; i < 4; ++i)
            for (int j = i; j < 4; ++j) a[k++] += weight * p[i] * p[j];
    }
    void add(const Quadric &o) { for (int k = 0; k < 10; ++k) a[k] += o.a[k]; }
    double at(const Vec &v) const {
        const double x = v.x, y = v.y, z = v.z;
        return a[0] * x * x + 2 * a[1] * x * y + 2 * a[2] * x * z + 2 * a[3] * x + a[4] * y * y + 2 * a[5] * y * z + 2 * a[6] * y + a[7] * z * z + 2 * a[8] * z + a[9];
    }
};

struct Corner {  // one of the game's corners; two are the same only when all of it is
    std::array<Quad, 1 + 2 * kMostBones> q{};
    int quads = 0, point = 0, material = 0;
    float u = 0, v = 0;
    Vec normal;
};
struct Point {
    Vec at;
    Quadric error;
    std::vector<int> triangles;
    int bone = 0;  // the one with the largest weight
    std::uint32_t stamp = 0;
    bool gone = false;
};
struct Triangle {
    int c[3];
    int material;
    bool gone = false;
};

struct Model {
    std::vector<Corner> corners;
    std::vector<Point> points;
    std::vector<Triangle> triangles;
    std::vector<std::array<Quad, 4>> materials;  // the first four quadwords of a batch
    std::uint32_t most_quads = 0, most_corners = 0, unpack = 0, mscal = 0;
    int alive = 0;
    bool rigid = false;
};

float as_float(std::uint32_t w) { float f; std::memcpy(&f, &w, 4); return f; }

// Calls fn(quadwords, count, unpack word, mscal word) for every batch; false when there is anything else in the part
template <class Fn> bool batches(const std::vector<std::uint32_t> &words, Fn &&fn) {
    std::size_t p = 0;
    while (p < words.size()) {
        const std::uint32_t c = words[p];
        if (c == 0) { ++p; continue; }
        if ((c >> 24) != 0x6Cu) return false;
        const std::uint32_t n = (c >> 16) & 0xFFu ? (c >> 16) & 0xFFu : 256u;
        const std::size_t data = p + 1;
        p = data + n * 4;
        if (p > words.size()) return false;
        while (p < words.size() && words[p] == 0) ++p;
        if (p >= words.size() || (words[p] >> 24) != 0x14u) return false;
        if (!fn(reinterpret_cast<const Quad *>(&words[data]), n, c, words[p])) return false;
        ++p;
    }
    return true;
}

// The corners of a batch: fn(first quadword of the corner, its quadwords, its number in the batch)
template <class Fn> bool corners_of(const Quad *q, std::uint32_t n, Fn &&fn) {
    if (n < 5) return false;
    const std::uint32_t count = q[3][0] & 0x7FFFu;
    std::uint32_t at = 4;
    for (std::uint32_t i = 0; i < count; ++i) {
        if (at >= n) return false;
        const std::uint32_t bones = q[at][3], quads = 1 + 2 * bones;
        if (bones < 1 || bones > kMostBones || at + quads > n) return false;
        if (!fn(q + at, quads, i)) return false;
        at += quads;
    }
    return at == n;
}

bool read(const Source &source, Model &m) {
    std::map<std::string, int> corner_of, point_of;
    std::map<std::string, int> material_of;
    for (const auto &part : source.parts) {
        const bool fine = batches(part, [&](const Quad *q, std::uint32_t n, std::uint32_t unpack, std::uint32_t mscal) {
            const std::uint32_t kind = (q[3][1] >> 15) & 7u;
            if (kind != 4 && kind != 3) return false;
            m.unpack = unpack & 0xFF00FFFFu, m.mscal = mscal;
            std::array<Quad, 4> head{q[0], q[1], q[2], q[3]};
            head[3][0] = 0, head[3][1] = (q[3][1] & ~(7u << 15)) | 4u << 15;
            const std::string head_key(reinterpret_cast<const char *>(&head), sizeof head);
            const auto [mat, fresh] = material_of.try_emplace(head_key, static_cast<int>(m.materials.size()));
            if (fresh) m.materials.push_back(head);
            const int material = mat->second;
            m.most_quads = std::max(m.most_quads, n), m.most_corners = std::max(m.most_corners, q[3][0] & 0x7FFFu);
            std::vector<int> row;
            std::vector<bool> ends;
            const bool good = corners_of(q, n, [&](const Quad *c, std::uint32_t quads, std::uint32_t) {
                Corner k;
                k.quads = static_cast<int>(quads), k.material = material;
                for (std::uint32_t i = 0; i < quads; ++i) k.q[i] = c[i];
                ends.push_back((k.q[0][2] & 0x8000u) == 0);
                k.q[0][2] = 0;
                k.u = as_float(k.q[0][0]), k.v = as_float(k.q[0][1]);
                std::string key(reinterpret_cast<const char *>(k.q.data()), quads * 16);
                key.push_back(static_cast<char>(material));
                const auto [it, new_corner] = corner_of.try_emplace(key, static_cast<int>(m.corners.size()));
                row.push_back(it->second);
                if (!new_corner) return true;
                // where it is, and which other corners are at the same place: those with the same bones and positions
                std::array<std::array<std::uint32_t, 5>, kMostBones> hang{};
                Vec at;
                float most = -1;
                int bone = 0;
                const int bones = (k.quads - 1) / 2;
                for (int b = 0; b < bones; ++b) {
                    const Quad &normal = k.q[1 + 2 * b], &place = k.q[2 + 2 * b];
                    const std::uint32_t number = normal[3];
                    if ((number & 3u) || number / 4 >= source.pose.size()) return false;
                    const auto &t = source.pose[number / 4];
                    const float x = as_float(place[0]), y = as_float(place[1]), z = as_float(place[2]), w = as_float(place[3]);
                    const float nx = as_float(normal[0]), ny = as_float(normal[1]), nz = as_float(normal[2]);
                    at = at + Vec{x * t[0] + y * t[4] + z * t[8] + w * t[12], x * t[1] + y * t[5] + z * t[9] + w * t[13], x * t[2] + y * t[6] + z * t[10] + w * t[14]};
                    k.normal = k.normal + Vec{nx * t[0] + ny * t[4] + nz * t[8], nx * t[1] + ny * t[5] + nz * t[9], nx * t[2] + ny * t[6] + nz * t[10]};
                    hang[b] = {number + 1, place[0], place[1], place[2], place[3]};
                    if (w > most) most = w, bone = static_cast<int>(number / 4);
                }
                if (!std::isfinite(at.x + at.y + at.z)) return false;
                std::sort(hang.begin(), hang.end());
                const auto [pt, new_point] = point_of.try_emplace(std::string(reinterpret_cast<const char *>(&hang), sizeof hang), static_cast<int>(m.points.size()));
                if (new_point) {
                    m.points.emplace_back();
                    m.points.back().at = at;
                    m.points.back().bone = bone;
                }
                k.point = pt->second;
                m.corners.push_back(k);
                return true;
            });
            if (!good) return false;
            const auto triangle = [&](int a, int b, int c) {
                const int p = m.corners[a].point, r = m.corners[b].point, s = m.corners[c].point;
                if (p == r || r == s || p == s) return;  // it has no width
                m.triangles.push_back({{a, b, c}, material});
            };
            if (kind == 4) {
                for (std::size_t i = 2; i < row.size(); ++i)
                    if (ends[i]) i % 2 ? triangle(row[i - 1], row[i - 2], row[i]) : triangle(row[i - 2], row[i - 1], row[i]);
            } else {
                for (std::size_t i = 2; i < row.size(); i += 3) triangle(row[i - 2], row[i - 1], row[i]);
            }
            return true;
        });
        if (!fine) return false;
    }
    m.alive = static_cast<int>(m.triangles.size());
    for (int t = 0; t < m.alive; ++t)
        for (int c : m.triangles[t].c) m.points[m.corners[c].point].triangles.push_back(t);
    return m.alive > 0;
}

// A weapon's batches (the mark of a corner that ends no triangle stands behind its normal) in the order a body has them, everything on bone 0; false when they are not as expected
bool as_body(std::vector<std::uint32_t> &part) {
    std::vector<std::uint32_t> to = part;
    if (!batches(part, [&](const Quad *q, std::uint32_t n, std::uint32_t, std::uint32_t) {
            const std::uint32_t count = q[3][0] & 0x7FFFu;
            if (n < 7 || n != 4 + count * 3) return false;
            auto *out = reinterpret_cast<Quad *>(to.data() + (reinterpret_cast<const std::uint32_t *>(q) - part.data()));
            for (std::uint32_t i = 0; i < count; ++i) {
                const std::uint32_t mark = q[4 + count + i * 2][3];
                if (q[4 + i][2] || q[4 + i][3] || (mark & ~0x8000u)) return false;
                out[4 + i * 3] = q[4 + i], out[5 + i * 3] = q[4 + count + i * 2], out[6 + i * 3] = q[5 + count + i * 2];
                out[4 + i * 3][2] = mark, out[4 + i * 3][3] = 1, out[5 + i * 3][3] = 0;
            }
            return true;
        })) return false;
    part = std::move(to);
    return true;
}

struct Thinner {
    Model &m;
    struct Move {
        double cost;
        int from, to;
        std::uint32_t from_stamp, to_stamp;
        bool operator<(const Move &o) const { return cost > o.cost; }
    };
    std::priority_queue<Move> moves;
    float size = 1;

    explicit Thinner(Model &model) : m(model) {}

    int point(const Triangle &t, int i) const { return m.corners[t.c[i]].point; }
    bool has(const Triangle &t, int p) const { return point(t, 0) == p || point(t, 1) == p || point(t, 2) == p; }
    int corner_at(const Triangle &t, int p) const { return point(t, 0) == p ? t.c[0] : point(t, 1) == p ? t.c[1] : t.c[2]; }
    int sharing(int a, int b) const {
        int n = 0;
        for (int t : m.points[a].triangles) n += has(m.triangles[t], b);
        return n;
    }
    void neighbours(int p, std::vector<int> &out) const {
        out.clear();
        for (int t : m.points[p].triangles)
            for (int i = 0; i < 3; ++i)
                if (const int o = point(m.triangles[t], i); o != p) out.push_back(o);
        std::sort(out.begin(), out.end());
        out.erase(std::unique(out.begin(), out.end()), out.end());
    }

    void begin() {
        Vec lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
        for (const Point &p : m.points) {
            lo = {std::min(lo.x, p.at.x), std::min(lo.y, p.at.y), std::min(lo.z, p.at.z)};
            hi = {std::max(hi.x, p.at.x), std::max(hi.y, p.at.y), std::max(hi.z, p.at.z)};
        }
        const Vec middle{(lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2};
        for (Point &p : m.points) p.at = p.at - middle;  // small numbers keep the sums exact
        for (const Triangle &t : m.triangles) {
            const Vec &a = m.points[point(t, 0)].at, &b = m.points[point(t, 1)].at, &c = m.points[point(t, 2)].at;
            Vec n = cross(b - a, c - a);
            const float area = std::sqrt(dot(n, n));
            if (area < 1e-9f) continue;
            n = {n.x / area, n.y / area, n.z / area};
            Quadric q;
            q.plane(n, -dot(n, a), area);
            for (int i = 0; i < 3; ++i) m.points[point(t, i)].error.add(q);
            // at an open edge a wall stands on it, so the outline of cloth and hair keeps its place
            for (int i = 0; i < 3; ++i) {
                const int p = point(t, i), r = point(t, (i + 1) % 3);
                if (sharing(p, r) != 1) continue;
                const Vec along = m.points[r].at - m.points[p].at;
                Vec w = cross(along, n);
                const float length = std::sqrt(dot(w, w));
                if (length < 1e-9f) continue;
                w = {w.x / length, w.y / length, w.z / length};
                Quadric e;
                e.plane(w, -dot(w, m.points[p].at), static_cast<double>(dot(along, along)) * 2);
                m.points[p].error.add(e), m.points[r].error.add(e);
            }
        }
        std::vector<int> near;
        for (int p = 0; p < static_cast<int>(m.points.size()); ++p) {
            neighbours(p, near);
            for (int o : near) offer(p, o);
        }
    }

    // The partner of every corner of `from` at `to`; false when one has none
    bool partners(int from, int to, std::vector<std::pair<int, int>> &out) const {
        out.clear();
        for (int t : m.points[from].triangles) {
            const Triangle &x = m.triangles[t];
            if (!has(x, to)) continue;
            const std::pair<int, int> pair{corner_at(x, from), corner_at(x, to)};
            if (std::find(out.begin(), out.end(), pair) == out.end()) out.push_back(pair);
        }
        for (int t : m.points[from].triangles) {
            const int c = corner_at(m.triangles[t], from);
            if (std::find_if(out.begin(), out.end(), [&](const auto &p) { return p.first == c; }) != out.end()) continue;
            // no triangle leads from this one to a corner over there: one that lies at nearly the same place of the same picture will do
            int best = -1;
            float least = 1e9f;
            for (const auto &[a, b] : out) {
                const Corner &mine = m.corners[c], &other = m.corners[a];
                if (mine.material != other.material) continue;
                const float du = mine.u - other.u, dv = mine.v - other.v, away = du * du + dv * dv;
                if (away < 0.0004f && away < least) least = away, best = b;
            }
            if (best < 0) return false;
            out.push_back({c, best});
        }
        return true;
    }

    std::vector<std::pair<int, int>> pairs;
    std::vector<int> near_a, near_b;

    // What it costs to move `from` onto `to`, or less than nothing when it must not be
    double cost_of(int from, int to) {
        const Point &a = m.points[from], &b = m.points[to];
        const int shared = sharing(from, to);
        if (!shared) return -1;
        neighbours(from, near_a);
        bool open = false;
        for (int o : near_a) open |= sharing(from, o) == 1;
        if (open && shared != 1) return -1;  // the end of an open edge only moves along it
        neighbours(to, near_b);
        int common = 0;
        for (int o : near_a) common += std::binary_search(near_b.begin(), near_b.end(), o);
        if (common > shared) return -1;  // two sheets would be glued together
        if (!partners(from, to, pairs)) return -1;
        for (int t : a.triangles) {
            const Triangle &x = m.triangles[t];
            if (has(x, to)) continue;
            Vec was[3], is[3];
            for (int i = 0; i < 3; ++i) was[i] = m.points[point(x, i)].at, is[i] = point(x, i) == from ? b.at : was[i];
            const Vec n = cross(was[1] - was[0], was[2] - was[0]), k = cross(is[1] - is[0], is[2] - is[0]);
            const float nn = dot(n, n), kk = dot(k, k), nk = dot(n, k);
            if (kk < 1e-8f || nk < 0.25f * std::sqrt(nn * kk)) return -1;  // it would turn over or lose its width
        }
        Quadric q = a.error;
        q.add(b.error);
        const Vec d = b.at - a.at;
        const double length = dot(d, d);
        // where a limb bends both sides are needed more than the shape in this one pose tells
        return std::max(q.at(b.at), 0.0) + length * (a.bone == b.bone ? 0.002 : 0.05) * length;
    }

    void offer(int from, int to) {
        const double cost = cost_of(from, to);
        if (cost >= 0) moves.push({cost, from, to, m.points[from].stamp, m.points[to].stamp});
    }

    void run(int target) {
        std::vector<int> around, near;
        while (m.alive > target && !moves.empty()) {
            const Move v = moves.top();
            moves.pop();
            Point &a = m.points[v.from], &b = m.points[v.to];
            if (a.gone || b.gone || a.stamp != v.from_stamp || b.stamp != v.to_stamp) continue;
            if (cost_of(v.from, v.to) < 0) continue;  // also makes the pairs again
            neighbours(v.from, around);
            for (int t : a.triangles) {
                Triangle &x = m.triangles[t];
                if (has(x, v.to)) {
                    x.gone = true, --m.alive;
                    for (int i = 0; i < 3; ++i)
                        if (const int o = point(x, i); o != v.from) std::erase(m.points[o].triangles, t);
                    continue;
                }
                for (int &c : x.c)
                    if (m.corners[c].point == v.from) c = std::find_if(pairs.begin(), pairs.end(), [&](const auto &p) { return p.first == c; })->second;
                b.triangles.push_back(t);
            }
            a.triangles.clear();
            a.gone = true;
            b.error.add(a.error);
            for (int p : around) ++m.points[p].stamp;
            for (int p : around) {
                neighbours(p, near);
                for (int o : near) {
                    offer(p, o);
                    if (std::find(around.begin(), around.end(), o) == around.end()) offer(o, p);
                }
            }
        }
    }
};

// The triangles that are left as strips, several in a batch
Thin write(const Model &m) {
    Thin out;
    for (int material = 0; material < static_cast<int>(m.materials.size()); ++material) {
        std::vector<int> left;
        std::map<std::pair<int, int>, std::vector<int>> at_edge;
        for (int t = 0; t < static_cast<int>(m.triangles.size()); ++t) {
            const Triangle &x = m.triangles[t];
            if (x.gone || x.material != material) continue;
            left.push_back(t);
            for (int i = 0; i < 3; ++i) at_edge[std::minmax(x.c[i], x.c[(i + 1) % 3])].push_back(t);
        }
        std::vector<bool> used(m.triangles.size());
        std::vector<int> mark(m.triangles.size(), -1);
        int turn = 0;
        const auto next = [&](int a, int b, int current) {
            const auto it = at_edge.find(std::minmax(a, b));
            if (it != at_edge.end())
                for (int t : it->second)
                    if (!used[t] && mark[t] != current) return t;
            return -1;
        };
        const auto third = [&](int t, int a, int b) {
            for (int c : m.triangles[t].c)
                if (c != a && c != b) return c;
            return -1;
        };
        std::vector<int> batch;  // corners; those with no triangle are marked by the highest bit
        std::uint32_t quads = 4;
        const auto flush = [&] {
            if (batch.empty()) return;
            out.words.push_back(m.unpack | (quads & 0xFFu) << 16);
            std::array<Quad, 4> head = m.materials[material];
            head[3][0] = 0x8000u | static_cast<std::uint32_t>(batch.size());
            const auto put = [&](const Quad &q) { out.words.insert(out.words.end(), q.begin(), q.end()); };
            for (const Quad &q : head) put(q);
            if (m.rigid) {
                for (int c : batch) {
                    Quad first = m.corners[c & 0x7FFFFFFF].q[0];
                    first[2] = first[3] = 0;
                    put(first);
                }
                for (int c : batch) {
                    Quad normal = m.corners[c & 0x7FFFFFFF].q[1];
                    normal[3] = c < 0 ? 0x8000u : 0u;
                    put(normal), put(m.corners[c & 0x7FFFFFFF].q[2]);
                }
            } else
            for (int c : batch) {
                const Corner &k = m.corners[c & 0x7FFFFFFF];
                Quad first = k.q[0];
                first[2] = c < 0 ? 0x8000u : 0u;
                put(first);
                for (int i = 1; i < k.quads; ++i) put(k.q[i]);
            }
            out.words.push_back(m.mscal);
            out.corners += static_cast<std::uint32_t>(batch.size());
            batch.clear();
            quads = 4;
        };
        const auto add = [&](const std::vector<int> &strip) {
            // a strip longer than a batch goes on in the next one with its last two corners
            std::size_t i = 0;
            while (i + 2 < strip.size()) {
                const auto cost = [&](std::size_t k) { return static_cast<std::uint32_t>(m.corners[strip[k]].quads); };
                if (batch.size() + 3 > m.most_corners || quads + cost(i) + cost(i + 1) + cost(i + 2) > m.most_quads) flush();
                batch.push_back(strip[i] | static_cast<int>(0x80000000u)), batch.push_back(strip[i + 1] | static_cast<int>(0x80000000u));
                quads += cost(i) + cost(i + 1);
                std::size_t k = i + 2;
                for (; k < strip.size() && batch.size() < m.most_corners && quads + cost(k) <= m.most_quads; ++k) batch.push_back(strip[k]), quads += cost(k);
                i = k - 2;
            }
        };
        for (int seed : left) {
            if (used[seed]) continue;
            std::vector<int> best;
            std::vector<int> best_triangles;
            for (int r = 0; r < 3; ++r) {
                ++turn;
                const Triangle &x = m.triangles[seed];
                std::vector<int> strip{x.c[r], x.c[(r + 1) % 3], x.c[(r + 2) % 3]}, taken{seed};
                mark[seed] = turn;
                for (int side = 0; side < 2; ++side) {  // on at its end, then turned round and on at the other
                    for (;;) {
                        const int a = strip[strip.size() - 2], b = strip.back(), t = next(a, b, turn);
                        if (t < 0) break;
                        mark[t] = turn;
                        taken.push_back(t);
                        strip.push_back(third(t, a, b));
                    }
                    std::reverse(strip.begin(), strip.end());
                }
                if (taken.size() > best_triangles.size()) best = strip, best_triangles = taken;
            }
            for (int t : best_triangles) used[t] = true;
            out.triangles += static_cast<std::uint32_t>(best_triangles.size());
            add(best);
        }
        flush();
    }
    while (out.words.size() % 4) out.words.push_back(0);
    return out;
}

}  // namespace

std::uint32_t triangles_of(const Source &source) {
    Model m;
    if (source.rigid) {
        Source body = source;
        for (auto &part : body.parts)
            if (!as_body(part)) return 0;
        return read(body, m) ? static_cast<std::uint32_t>(m.alive) : 0;
    }
    return read(source, m) ? static_cast<std::uint32_t>(m.alive) : 0;
}

std::vector<Thin> make(const Source &source, std::span<const float> shares) {
    Model m;
    std::vector<Thin> out;
    if (source.rigid) {
        Source body = source;
        for (auto &part : body.parts)
            if (!as_body(part)) return out;
        m.rigid = true;
        if (!read(body, m)) return out;
    } else if (!read(source, m)) return out;
    const int all = m.alive;
    Thinner thinner(m);
    thinner.begin();
    for (float share : shares) {
        thinner.run(static_cast<int>(static_cast<float>(all) * share));
        out.push_back(write(m));
    }
    return out;
}

}  // namespace dw4ce::thin
