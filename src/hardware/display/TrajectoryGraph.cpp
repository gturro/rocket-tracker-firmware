#include "TrajectoryGraph.h"

#include "domain/launch/Launch.h"
#include <U8g2lib.h>
#include <cmath>

namespace {
constexpr int kLeft = 0;
constexpr int kRight = 127;
constexpr int kTop = 19;
constexpr int kBottom = 53;

struct Curve {
    const FlightPath& path;
    const FlightPoint* anchor;

    std::size_t size() const { return path.points.size() + (anchor != nullptr ? 1 : 0); }
    FlightPoint point(std::size_t i) const {
        if (anchor != nullptr) {
            return i == 0 ? *anchor : path.points[i - 1];
        }
        return path.points[i];
    }
};

double slope(const FlightPoint& a, const FlightPoint& b) {
    return (static_cast<double>(b.altitude) - a.altitude) /
           (static_cast<double>(b.time) - a.time);
}

// Shape-preserving Hermite tangents prevent overshoot between measurements.
double tangent(const Curve& curve, std::size_t i) {
    if (i == 0) return slope(curve.point(0), curve.point(1));
    if (i + 1 == curve.size()) return slope(curve.point(i - 1), curve.point(i));
    const FlightPoint a = curve.point(i - 1);
    const FlightPoint b = curve.point(i);
    const FlightPoint c = curve.point(i + 1);
    const double before = slope(a, b);
    const double after = slope(b, c);
    if (before == 0 || after == 0 || (before < 0) != (after < 0)) return 0;
    const double h0 = static_cast<double>(b.time) - a.time;
    const double h1 = static_cast<double>(c.time) - b.time;
    const double w0 = 2 * h1 + h0;
    const double w1 = h1 + 2 * h0;
    return (w0 + w1) / (w0 / before + w1 / after);
}

double altitudeAt(const Curve& curve, std::size_t i, double u,
                  double startTangent, double endTangent) {
    const FlightPoint a = curve.point(i);
    const FlightPoint b = curve.point(i + 1);
    const double h = static_cast<double>(b.time) - a.time;
    const double u2 = u * u;
    const double u3 = u2 * u;
    return (2 * u3 - 3 * u2 + 1) * a.altitude +
           (u3 - 2 * u2 + u) * h * startTangent +
           (-2 * u3 + 3 * u2) * b.altitude +
           (u3 - u2) * h * endTangent;
}

struct Scale {
    double time = 1;
    double altitude = 1;

    int x(double timeValue) const {
        return kLeft + static_cast<int>(timeValue / time * (kRight - kLeft) + 0.5);
    }
    int y(double altitudeValue) const {
        const double ratio = altitudeValue / altitude;
        const double bounded = ratio < 0 ? 0 : (ratio > 1 ? 1 : ratio);
        return kBottom - static_cast<int>(std::pow(bounded, 0.4) * (kBottom - kTop) + 0.5);
    }
    void include(const FlightPoint& point) {
        if (point.time > time) time = point.time;
        if (point.altitude > altitude) altitude = point.altitude;
    }
};

void drawCurve(U8G2& display, const Curve& curve,
               const Scale& scale, bool dotted) {
    if (curve.size() == 0) return;
    const FlightPoint first = curve.point(0);
    display.drawPixel(scale.x(first.time), scale.y(first.altitude));
    for (std::size_t i = 0; i + 1 < curve.size(); ++i) {
        const FlightPoint a = curve.point(i);
        const FlightPoint b = curve.point(i + 1);
        const int steps = scale.x(b.time) - scale.x(a.time);
        int previousX = scale.x(a.time);
        int previousY = scale.y(a.altitude);
        const int samples = steps > 0 ? steps : 1;
        const double startTangent = tangent(curve, i);
        const double endTangent = tangent(curve, i + 1);
        for (int j = 1; j <= samples; ++j) {
            const double u = static_cast<double>(j) / samples;
            const int x = scale.x(a.time + (static_cast<double>(b.time) - a.time) * u);
            const int y = scale.y(altitudeAt(curve, i, u, startTangent, endTangent));
            if (!dotted) {
                display.drawLine(previousX, previousY, x, y);
            } else if (j == samples || x % 3 != 1) {
                display.drawPixel(x, y);
            }
            previousX = x;
            previousY = y;
        }
    }
}

bool positionAt(const Curve& curve, double time, const Scale& scale, int& x, int& y) {
    if (curve.size() == 0 || time < curve.point(0).time) return false;
    const FlightPoint last = curve.point(curve.size() - 1);
    if (time >= last.time) {
        x = scale.x(last.time);
        y = scale.y(last.altitude);
        return true;
    }
    for (std::size_t i = 0; i + 1 < curve.size(); ++i) {
        const FlightPoint a = curve.point(i);
        const FlightPoint b = curve.point(i + 1);
        if (time <= b.time) {
            const double u = (time - a.time) / (static_cast<double>(b.time) - a.time);
            x = scale.x(time);
            y = scale.y(altitudeAt(curve, i, u, tangent(curve, i), tangent(curve, i + 1)));
            return true;
        }
    }
    return false;
}
}

void TrajectoryGraph::draw(U8G2& display, const TrajectoryData& data,
                           const FlightProgress& progress) {
    display.setDrawColor(1);
    display.setFont(u8g2_font_profont10_tr);
    display.setFontPosTop();
    if (data.rocket.points.empty() && data.stage.points.empty() && !data.separated) {
        display.setCursor(0, 24);
        display.print("NO FLIGHT DATA");
        return;
    }

    Scale scale;
    for (const FlightPoint& point : data.rocket.points) scale.include(point);
    for (const FlightPoint& point : data.stage.points) scale.include(point);
    if (data.separated) scale.include(data.separation);

    const Curve rocket = {data.rocket, nullptr};
    drawCurve(display, rocket, scale, false);
    const bool showStage = data.separated &&
                           (!progress.active || progress.elapsedSeconds >= data.separation.time);
    if (showStage) {
        const bool needsAnchor = !data.stage.points.empty() &&
                                 data.stage.points[0].time > data.separation.time;
        const Curve stage = {data.stage, needsAnchor ? &data.separation : nullptr};
        drawCurve(display, stage, scale, true);
        int x;
        int y;
        if (!progress.active) {
            display.drawCircle(scale.x(data.separation.time), scale.y(data.separation.altitude),
                               2, U8G2_DRAW_ALL);
        } else if (data.stage.points.empty()) {
            display.drawCircle(scale.x(data.separation.time), scale.y(data.separation.altitude),
                               2, U8G2_DRAW_ALL);
        } else if (positionAt(stage, progress.elapsedSeconds, scale, x, y)) {
            display.drawCircle(x, y, 2, U8G2_DRAW_ALL);
        }
    }
    if (progress.active) {
        int x;
        int y;
        if (positionAt(rocket, progress.elapsedSeconds, scale, x, y)) {
            display.drawDisc(x, y, 2, U8G2_DRAW_ALL);
        }
    }
}
