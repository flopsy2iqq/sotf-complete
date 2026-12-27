#include "cinema_path.h"

#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace sc::cinema {
namespace {

constexpr float kDegrees = 57.29577951f;
constexpr int kSamples = 48;  // per piece of the curve
// A turn counts as this many metres per degree when the camera moves less than
// that: so a pan on the spot has a speed too.
constexpr float kMetresPerDegree = 0.02f;

using Channels = std::array<float, 8>;  // position, rotation, field of view

Channels ToChannels(const Pose& p) {
    return {p.position.x, p.position.y, p.position.z, p.rotation.x, p.rotation.y, p.rotation.z, p.rotation.w, p.fov};
}
Quat Unit(Quat q) {
    const float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return l > 1e-6f ? Quat{q.x / l, q.y / l, q.z / l, q.w / l} : kIdentity;
}
Pose ToPose(const Channels& c) {
    return {{c[0], c[1], c[2]}, Unit({c[3], c[4], c[5], c[6]}), std::clamp(c[7], 5.0f, 130.0f)};
}
Channels Mix(const Channels& a, const Channels& b, float ta, float tb, float t) {
    const float k = (t - ta) / (tb - ta);
    Channels r{};
    for (size_t i = 0; i < r.size(); ++i) r[i] = a[i] + (b[i] - a[i]) * k;
    return r;
}
// What one step of the flight is worth in metres.
float StepLength(const Pose& a, const Pose& b) {
    return std::max(Distance(a.position, b.position), AngleBetween(a.rotation, b.rotation) * kMetresPerDegree);
}

}  // namespace

Quat Mul(Quat a, Quat b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}

Quat ToQuat(Angles a) {
    const float y = a.yaw / kDegrees / 2, x = -a.pitch / kDegrees / 2, z = a.roll / kDegrees / 2;
    const Quat qy{0, std::sin(y), 0, std::cos(y)}, qx{std::sin(x), 0, 0, std::cos(x)}, qz{0, 0, std::sin(z), std::cos(z)};
    return Mul(Mul(qy, qx), qz);
}

Angles ToAngles(Quat q) {
    const Vec3 f = Forward(q);
    Angles a;
    a.pitch = std::asin(std::clamp(f.y, -1.0f, 1.0f)) * kDegrees;
    // Straight up or down has no compass direction; take it from the top edge.
    const bool steep = std::fabs(f.y) > 0.9999f;
    const Vec3 flat = steep ? Up(q) * (f.y > 0 ? -1.0f : 1.0f) : f;
    a.yaw = std::atan2(flat.x, flat.z) * kDegrees;
    if (steep) return a;
    const Vec3 right0 = Normalized(Cross({0, 1, 0}, f));
    const Vec3 up0 = Cross(f, right0);
    const Vec3 right = Right(q);
    a.roll = std::atan2(Dot(right, up0), Dot(right, right0)) * kDegrees;
    return a;
}

Quat LookAt(Vec3 from, Vec3 at, float roll) {
    const Vec3 d = Normalized(at - from);
    if (Length(d) < 0.5f) return kIdentity;
    return ToQuat({std::atan2(d.x, d.z) * kDegrees, std::asin(std::clamp(d.y, -1.0f, 1.0f)) * kDegrees, roll});
}

float AngleBetween(Quat a, Quat b) {
    const float d = std::fabs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w);
    return d >= 1 ? 0.0f : 2 * std::acos(d) * kDegrees;
}

std::string PoseText(const Pose& p) {
    const Angles a = ToAngles(p.rotation);
    char text[160];
    std::snprintf(text, sizeof(text), "%.2f %.2f %.2f %.1f %.1f %.1f %.1f", p.position.x, p.position.y, p.position.z,
                  a.yaw, a.pitch, a.roll, p.fov);
    return text;
}

void FlightPath::SetSpeed(float metresPerSecond) {
    speed_ = std::max(metresPerSecond, 0.01f);
    fixedSeconds_ = 0;
}

bool FlightPath::Parse(const std::string& text, std::string* error) {
    FlightPath next;
    std::vector<Pose> points;
    std::istringstream lines(text);
    std::string line;
    const auto fail = [&](int number, const std::string& why) {
        *error = "line " + std::to_string(number) + ": " + why;
        return false;
    };
    for (int number = 1; std::getline(lines, line); ++number) {
        if (number == 1 && line.starts_with("\xEF\xBB\xBF")) line.erase(0, 3);
        line = line.substr(0, line.find('#'));
        std::istringstream words(line);
        std::string word;
        std::vector<std::string> list;
        while (words >> word) list.push_back(word);
        if (list.empty()) continue;
        const bool named = std::isalpha(static_cast<unsigned char>(list[0][0])) != 0;
        std::vector<float> n;
        for (size_t i = named ? 1 : 0; i < list.size(); ++i) {
            char* end = nullptr;
            const float v = std::strtof(list[i].c_str(), &end);
            if (*end || !std::isfinite(v)) return fail(number, "\"" + list[i] + "\" is not a number");
            n.push_back(v);
        }
        if (named) {
            const std::string& name = list[0];
            if (name == "look" && n.size() == 3) {
                next.look_ = true;
                next.lookAt_ = {n[0], n[1], n[2]};
            } else if (name == "seconds" && n.size() == 1 && n[0] > 0) {
                next.fixedSeconds_ = n[0];
            } else if (name == "speed" && n.size() == 1 && n[0] > 0) {
                next.SetSpeed(n[0]);
            } else if (name == "ease" && n.size() == 1 && n[0] >= 0) {
                next.ease_ = n[0];
            } else {
                return fail(number, "expected seconds, speed or ease with a number, or look x y z");
            }
        } else {
            if (n.size() < 5 || n.size() > 7) return fail(number, "a point is x y z yaw pitch [roll] [fov]");
            Pose p;
            p.position = {n[0], n[1], n[2]};
            p.rotation = ToQuat({n[3], n[4], n.size() > 5 ? n[5] : 0});
            p.fov = std::clamp(n.size() > 6 ? n[6] : 60.0f, 5.0f, 130.0f);
            points.push_back(p);
        }
    }
    if (points.size() < 2) {
        *error = "a flight needs two points, this has " + std::to_string(points.size());
        return false;
    }
    next.SetPoints(std::move(points));
    *this = std::move(next);
    return true;
}

void FlightPath::SetPoints(std::vector<Pose> points) {
    points_ = std::move(points);
    if (look_) {
        for (Pose& p : points_) p.rotation = LookAt(p.position, lookAt_, ToAngles(p.rotation).roll);
    }
    // q and -q are the same direction; the curve needs neighbours on one side.
    for (size_t i = 1; i < points_.size(); ++i) {
        const Quat a = points_[i - 1].rotation;
        Quat& b = points_[i].rotation;
        if (a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0) b = {-b.x, -b.y, -b.z, -b.w};
    }
    Build();
}

void FlightPath::Build() {
    knots_.clear();
    cumulative_.clear();
    if (!Ready()) return;
    // Knots by the square root of the distance ("centripetal"): a curve
    // without loops and overshoots, however uneven the distances are.
    knots_.push_back(0);
    for (size_t i = 1; i < points_.size(); ++i)
        knots_.push_back(knots_.back() + std::sqrt(std::max(StepLength(points_[i - 1], points_[i]), 1e-4f)));
    cumulative_.push_back(0);
    Pose before = Curve(0);
    const int count = static_cast<int>(points_.size() - 1) * kSamples;
    for (int i = 1; i <= count; ++i) {
        const Pose here = Curve(static_cast<float>(i) / kSamples);
        cumulative_.push_back(cumulative_.back() + StepLength(before, here));
        before = here;
    }
}

Pose FlightPath::Curve(float u) const {
    const int last = static_cast<int>(points_.size()) - 1;
    const int i = std::clamp(static_cast<int>(u), 0, last - 1);
    const Channels p1 = ToChannels(points_[static_cast<size_t>(i)]), p2 = ToChannels(points_[static_cast<size_t>(i + 1)]);
    const float t1 = knots_[static_cast<size_t>(i)], t2 = knots_[static_cast<size_t>(i + 1)];
    // Before the first point and after the last one, the curve goes straight on.
    Channels p0{}, p3{};
    float t0 = t1 - (t2 - t1), t3 = t2 + (t2 - t1);
    for (size_t c = 0; c < p0.size(); ++c) {
        p0[c] = 2 * p1[c] - p2[c];
        p3[c] = 2 * p2[c] - p1[c];
    }
    if (i > 0) {
        p0 = ToChannels(points_[static_cast<size_t>(i - 1)]);
        t0 = knots_[static_cast<size_t>(i - 1)];
    }
    if (i + 2 <= last) {
        p3 = ToChannels(points_[static_cast<size_t>(i + 2)]);
        t3 = knots_[static_cast<size_t>(i + 2)];
    }
    // Catmull-Rom with uneven knots, after Barry and Goldman.
    const float t = t1 + (t2 - t1) * std::clamp(u - static_cast<float>(i), 0.0f, 1.0f);
    const Channels a1 = Mix(p0, p1, t0, t1, t), a2 = Mix(p1, p2, t1, t2, t), a3 = Mix(p2, p3, t2, t3, t);
    const Channels b1 = Mix(a1, a2, t0, t2, t), b2 = Mix(a2, a3, t1, t3, t);
    return ToPose(Mix(b1, b2, t1, t2, t));
}

float FlightPath::Seconds() const {
    if (!Ready()) return 0;
    if (fixedSeconds_ > 0) return fixedSeconds_;
    // The two eases together cover half of what they would at full speed.
    return std::max(Metres() / speed_ + ease_, 2 * ease_);
}

// The speed rises from 0 over the ease as SmoothStep does, stays, and falls.
float FlightPath::Travelled(float seconds) const {
    const float total = Seconds();
    if (total <= 0 || seconds >= total) return Metres();
    if (seconds <= 0) return 0;
    const float ease = std::min(ease_, total / 2);
    const float full = Metres() / (total - ease);
    const auto rising = [&](float t) {
        const float x = t / ease;
        return full * ease * (x * x * x - x * x * x * x / 2);
    };
    if (seconds < ease) return rising(seconds);
    if (seconds > total - ease) return Metres() - rising(total - seconds);
    return full * (seconds - ease / 2);
}

Pose FlightPath::At(float seconds) const {
    if (points_.empty()) return {};
    if (!Ready()) return points_[0];
    const float s = Travelled(seconds);
    const auto above = std::upper_bound(cumulative_.begin(), cumulative_.end(), s);
    float u = static_cast<float>(points_.size() - 1);
    if (above != cumulative_.end() && above != cumulative_.begin()) {
        const auto below = above - 1;
        const float part = (s - *below) / (*above - *below);
        u = (static_cast<float>(below - cumulative_.begin()) + part) / kSamples;
    }
    Pose p = Curve(u);
    if (look_) p.rotation = LookAt(p.position, lookAt_, ToAngles(p.rotation).roll);
    return p;
}

}  // namespace sc::cinema
