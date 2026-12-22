#include "editor.h"
#include "position.h"

#include <cstdio>
#include <vector>

namespace {
using namespace sbn;

bool directions()
{
	auto matches = [](double az, double el, Point expected) {
		const auto p = position(az, el, 1);
		// Cardinal angles have round-off at the zero components.
		return std::abs(p.x - expected.x) < 1e-12 && std::abs(p.y - expected.y) < 1e-12 &&
		       std::abs(p.z - expected.z) < 1e-12;
	};
	return matches(0, 0, {0, 0, -1}) && matches(180, 0, {0, 0, 1}) && matches(-180, 0, {0, 0, 1}) &&
	       matches(90, 0, {1, 0, 0}) && matches(-90, 0, {-1, 0, 0}) &&
	       matches(45, 90, {0, 1, 0}) && matches(-45, -90, {0, -1, 0}) &&
	       previewRadius(.25) < previewRadius(1) && previewRadius(1) < previewRadius(10) &&
	       position(0, 0, .25).z == -.25 && position(0, 0, 10).z == -10;
}

struct Receiver {
	size_t capacity;
	std::vector<uint16_t> received;
	double last = 0;
	static bool push(const clap_output_events *out, const clap_event_header *header)
	{
		auto &sink = *static_cast<Receiver *>(out->ctx);
		if (sink.received.size() == sink.capacity)
			return false;
		sink.received.push_back(header->type);
		if (header->type == CLAP_EVENT_PARAM_VALUE)
			sink.last = reinterpret_cast<const clap_event_param_value *>(header)->value;
		return true;
	}
};

bool interrupted(size_t capacity)
{
	Receiver sink{capacity};
	clap_output_events out{&sink, Receiver::push};
	Edits edits;
	std::array<std::atomic<double>, kParamCount> values{};
	edits.publish(kAzimuth, 30, false);
	edits.publish(kAzimuth, -45, true);
	if (edits.send(&out, values))
		return false;
	sink.capacity = 8;
	const std::vector<uint16_t> expected{CLAP_EVENT_PARAM_GESTURE_BEGIN, CLAP_EVENT_PARAM_VALUE,
					     CLAP_EVENT_PARAM_GESTURE_END};
	return edits.send(&out, values) && edits.send(&out, values) && sink.received == expected &&
	       sink.last == -45 && values[kAzimuth].load() == -45;
}
}

int main()
{
	if (!directions()) {
		std::puts("Unexpected source direction or range");
		return 1;
	}
	for (size_t i = 0; i < 3; ++i)
		if (!interrupted(i)) {
			std::printf("Incomplete or duplicated gesture after rejection at event %zu\n", i);
			return 1;
		}
}
