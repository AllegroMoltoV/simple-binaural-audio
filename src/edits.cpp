#include "editor.h"
#include <cstring>

namespace sbn {
namespace {
constexpr uint64_t endFlag = 1ull << 63;
static_assert(std::atomic<uint64_t>::is_always_lock_free);
}

void Interface::requestFlush()
{
	auto *params = static_cast<const clap_host_params *>(host->get_extension(host, CLAP_EXT_PARAMS));
	if (params && params->request_flush)
		params->request_flush(host);
	else
		host->request_process(host);
}

void Edits::publish(clap_id id, double value, bool ending)
{
	float f = float(value);
	uint32_t bits;
	std::memcpy(&bits, &f, sizeof(bits));
	serial = serial % 0x7fffffff + 1;
	slots[id].message.store((uint64_t(serial) << 32) | bits | (ending ? endFlag : 0));
}

bool Edits::send(const clap_output_events *out, std::array<std::atomic<double>, kParamCount> &values)
{
	for (clap_id id = 0; id < kParamCount; ++id) {
		auto &s = slots[id];
		const auto m = s.message.load();
		if (m == s.sent && !(s.open && (m & endFlag)))
			continue;
		clap_event_param_gesture gesture{{sizeof(gesture), 0, CLAP_CORE_EVENT_SPACE_ID,
			CLAP_EVENT_PARAM_GESTURE_BEGIN, CLAP_EVENT_IS_LIVE}, id};
		if (!s.open) {
			if (!out || !out->try_push(out, &gesture.header))
				return false;
			s.open = true;
		}
		if (s.sent != m) {
			float f;
			auto bits = uint32_t(m);
			std::memcpy(&f, &bits, sizeof(f));
			clap_event_param_value e{{sizeof(e), 0, CLAP_CORE_EVENT_SPACE_ID,
				CLAP_EVENT_PARAM_VALUE, CLAP_EVENT_IS_LIVE}, id, nullptr, -1, -1, -1, -1, f};
			if (!out || !out->try_push(out, &e.header))
				return false;
			values[id].store(f);
			s.sent = m;
		}
		if (m & endFlag) {
			gesture.header.type = CLAP_EVENT_PARAM_GESTURE_END;
			if (!out || !out->try_push(out, &gesture.header))
				return false;
			s.open = false;
		}
	}
	return true;
}
}
