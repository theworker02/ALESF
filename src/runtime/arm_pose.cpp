#include "civic_sentinel/runtime/stop_director.hpp"
namespace civic_sentinel::high_risk {
namespace {
Point plus(Point a, Point b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
Point scale(Point a, float t) { return {a[0] * t, a[1] * t, a[2] * t}; }
Point sub(Point a, Point b) { return plus(a, scale(b, -1)); }
Point cross(Point a, Point b) {
  return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2],
          a[0] * b[1] - a[1] * b[0]};
}
float length(Point a) { return std::hypot(a[0], a[1], a[2]); }
Point unit(Point a) { return scale(a, 1 / length(a)); }
Matrix frame(Point p, Point x, Point normal) {
  auto y = cross(normal, x);
  return {x[0],      x[1],      x[2],      0, y[0], y[1], y[2], 0,
          normal[0], normal[1], normal[2], 0, p[0], p[1], p[2], 1};
}
} // namespace
std::optional<ArmPose> solveArm(Point a, Point b, Point c, Point target,
                                Point pole, float weight) {
  if (!(weight >= 0 && weight <= 1))
    return std::nullopt;
  for (auto p : {a, b, c, target, pole})
    for (float x : p)
      if (!std::isfinite(x) || std::abs(x) > 1e6f)
        return std::nullopt;
  float upper = length(sub(b, a)), lower = length(sub(c, b));
  auto dir = sub(plus(c, scale(sub(target, c), weight)), a);
  if (std::min(upper, lower) < 1e-5f || length(dir) < 1e-5f)
    return std::nullopt;
  float reach = std::clamp(length(dir), std::abs(upper - lower), upper + lower);
  auto x = unit(dir);
  auto plane = cross(x, sub(plus(b, scale(sub(pole, b), weight)), a));
  if (length(plane) < 1e-5f)
    plane = cross(x, sub(pole, a));
  if (length(plane) < 1e-5f)
    return std::nullopt;
  auto z = unit(plane);
  float along = (upper * upper - lower * lower + reach * reach) / (2 * reach);
  float bend = std::sqrt(std::max(0.f, upper * upper - along * along));
  auto elbow = plus(a, plus(scale(x, along), scale(cross(z, x), bend)));
  auto hand = plus(a, scale(x, reach));
  if (length(sub(elbow, a)) < 1e-6f || length(sub(hand, elbow)) < 1e-6f)
    return std::nullopt;
  auto forearm = unit(sub(hand, elbow));
  return ArmPose{frame(a, unit(sub(elbow, a)), z), frame(elbow, forearm, z),
                 frame(hand, forearm, z)};
}
} // namespace civic_sentinel::high_risk
