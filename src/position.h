#pragma once
#include <cmath>
#include "binaural-engine.h"

namespace sbn {
struct Point {
	double x, y, z;
};

// Resonance Audio uses +X right, +Y up and -Z forward.
inline Point position(double azimuth, double elevation, double distance)
{
	constexpr double pi = 3.14159265358979323846;
	const double az = azimuth * pi / 180, el = elevation * pi / 180;
	return {distance * std::cos(el) * std::sin(az), distance * std::sin(el),
		-distance * std::cos(el) * std::cos(az)};
}

inline double previewRadius(double metres)
{
	// Keep the nearest source outside the head and the farthest inside the viewport.
	constexpr double inner = 102, outer = 196;
	constexpr double nearLimit = BinauralEngine::kMinDistance, farLimit = BinauralEngine::kMaxDistance;
	return inner + (outer - inner) * std::log(metres / nearLimit) / std::log(farLimit / nearLimit);
}
}
