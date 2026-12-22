#pragma once
#include <clap/clap.h>
#include <array>
#include <atomic>

namespace sbn {
enum ParamId : clap_id { kAzimuth, kElevation, kDistance, kRoom, kQuality, kParamCount };
using Values = std::array<double, kParamCount>;

// Main thread publishes the latest edit for each control. A completed gesture
// remains pending until the host accepts its final value and end event.
class Edits {
	struct Slot {
		std::atomic<uint64_t> message{};
		uint64_t sent = 0;
		bool open = false;
	};
	std::array<Slot, kParamCount> slots{};
	uint32_t serial = 0;

public:
	void publish(clap_id id, double value, bool ending);
	bool send(const clap_output_events *, std::array<std::atomic<double>, kParamCount> &);
};

class Editor;
struct Interface {
	const clap_host *host;
	Editor *editor = nullptr;
	Edits edits;
	bool spatial = true;
	void cancel();
	void destroy();
	void requestFlush();
};
Interface &ui(const clap_plugin *);
extern const clap_plugin_gui gui;
extern const clap_plugin_timer_support timer;
}
