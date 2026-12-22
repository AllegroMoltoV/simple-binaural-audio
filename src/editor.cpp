#include "editor.h"
#include "position.h"
#include "canvas.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdio>

namespace sbn {
constexpr int width = 840, height = 500;
constexpr int start = 534, end = 806, top = 120, step = 76;
#ifdef _WIN32
constexpr auto api = CLAP_WINDOW_API_WIN32;
#else
constexpr auto api = CLAP_WINDOW_API_X11;
#endif

class Editor {
public:
	const clap_plugin *plugin;
	Interface &view;
	const clap_plugin_params *params;
	Values values{}, lo{}, hi{};
	bool spatial = true, dirty = true;
	int drag = -1, lastX = 0, lastY = 0;
	double yaw = 1.93, pitch = .32;
	explicit Editor(const clap_plugin *p) : plugin(p), view(ui(p)),
		params(static_cast<const clap_plugin_params *>(p->get_extension(p, CLAP_EXT_PARAMS)))
	{
		for (int i = 0; i < kParamCount; ++i) {
			clap_param_info info{};
			params->get_info(p, i, &info);
			lo[i] = info.min_value;
			hi[i] = info.max_value;
		}
		sync();
	}
	void sync()
	{
		for (int i = 0; i < kParamCount; ++i) {
			double v;
			if (i != drag && params->get_value(plugin, i, &v) && std::isfinite(v) && v != values[i]) {
				values[i] = v;
				dirty = true;
			}
		}
		dirty |= spatial != view.spatial;
		spatial = view.spatial;
	}
	void finish()
	{
		int id = drag;
		drag = -1;
		if (id >= 0 && id < kParamCount) {
			view.edits.publish(id, values[id], true);
			view.requestFlush();
		}
		dirty = true;
	}
	void move(int x, int y)
	{
		if (drag < 0) return;
		if (drag == kParamCount) {
			yaw += (x - lastX) * .012;
			pitch = std::clamp(pitch + (y - lastY) * .012, -1.57, 1.57);
			lastX = x;
			lastY = y;
		} else {
			double u = std::clamp(double(x - start) / (end - start), 0., 1.);
			values[drag] = drag == kQuality ? std::min(2, int(u * 3)) : lo[drag] + u * (hi[drag] - lo[drag]);
			view.edits.publish(drag, values[drag], false);
			view.requestFlush();
		}
		dirty = true;
	}
	void down(int x, int y)
	{
		if (drag >= 0) finish();
		if (x < 500) {
			drag = kParamCount;
			lastX = x;
			lastY = y;
		} else if (x >= start - 10 && x <= end + 10) {
			for (int i = 0; i < kParamCount; ++i)
				if (std::abs(y - top - step * i) <= 20)
					drag = i;
			move(x, y);
		}
	}
	void draw(Canvas &c);
	bool attach(const clap_window &);
	void visible(bool);
	void tick();
	~Editor();
#ifdef _WIN32
	HWND window = nullptr;
	WNDPROC original = nullptr;
	ULONG_PTR token = 0;
	static LRESULT CALLBACK proc(HWND, UINT, WPARAM, LPARAM);
#else
	Display *display = nullptr;
	Window window = 0;
	const clap_host_timer_support *clock = nullptr;
	clap_id timerId = CLAP_INVALID_ID;
#endif
};

void Interface::cancel()
{
	if (editor) editor->finish();
}

void Interface::destroy()
{
	cancel();
	auto *old = editor;
	editor = nullptr;
	delete old;
}

static bool supported(const clap_plugin *, const char *name, bool floating)
{
	return !floating && name && !std::strcmp(name, api);
}

const clap_plugin_gui gui{
	supported,
	[](const clap_plugin *, const char **name, bool *floating) { *name = api; *floating = false; return true; },
	[](const clap_plugin *p, const char *name, bool floating) {
		if (ui(p).editor || !supported(p, name, floating)) return false;
		ui(p).editor = new (std::nothrow) Editor(p);
		return ui(p).editor != nullptr;
	},
	[](const clap_plugin *p) { ui(p).destroy(); },
	[](const clap_plugin *, double) { return false; },
	[](const clap_plugin *, uint32_t *w, uint32_t *h) { *w = width; *h = height; return true; },
	[](const clap_plugin *) { return false; },
	[](const clap_plugin *, clap_gui_resize_hints *) { return false; },
	[](const clap_plugin *, uint32_t *, uint32_t *) { return false; },
	[](const clap_plugin *, uint32_t w, uint32_t h) { return w == width && h == height; },
	[](const clap_plugin *p, const clap_window *w) {
		return w && supported(p, w->api, false) && ui(p).editor && ui(p).editor->attach(*w);
	},
	[](const clap_plugin *, const clap_window *) { return false; },
	[](const clap_plugin *, const char *) {},
	[](const clap_plugin *p) {
		auto *e = ui(p).editor;
		if (!e || !e->window) return false;
		e->visible(true);
		return true;
	},
	[](const clap_plugin *p) {
		auto *e = ui(p).editor;
		if (!e || !e->window) return false;
		e->finish();
		e->visible(false);
		return true;
	}
};

#ifdef _WIN32
bool Editor::attach(const clap_window &w)
{
	if (!w.win32) return false;
	if (window) {
		SetParent(window, HWND(w.win32));
		return GetParent(window) == w.win32;
	}
	Gdiplus::GdiplusStartupInput init;
	if (!token && Gdiplus::GdiplusStartup(&token, &init, nullptr) != Gdiplus::Ok) return false;
	window = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | SS_NOTIFY, 0, 0, width, height,
		HWND(w.win32), nullptr, GetModuleHandleW(nullptr), nullptr);
	if (!window) return false;
	SetWindowLongPtrW(window, GWLP_USERDATA, LONG_PTR(this));
	original = WNDPROC(SetWindowLongPtrW(window, GWLP_WNDPROC, LONG_PTR(proc)));
	return true;
}

Editor::~Editor()
{
	if (window) DestroyWindow(window);
	if (token) Gdiplus::GdiplusShutdown(token);
}

void Editor::visible(bool show)
{
	ShowWindow(window, show ? SW_SHOWNOACTIVATE : SW_HIDE);
	if (show) SetTimer(window, 1, 30, nullptr);
	else KillTimer(window, 1);
}

LRESULT CALLBACK Editor::proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
	auto &e = *reinterpret_cast<Editor *>(GetWindowLongPtrW(h, GWLP_USERDATA));
	switch (msg) {
	case WM_NCDESTROY:
		e.window = nullptr;
		e.finish();
		return CallWindowProcW(e.original, h, msg, wp, lp);
	case WM_ERASEBKGND: return 1;
	case WM_PAINT: {
		PAINTSTRUCT ps;
		auto dc = BeginPaint(h, &ps);
		Gdiplus::Bitmap image(width, height, PixelFormat32bppPARGB);
		{
			Canvas c(&image);
			e.draw(c);
		}
		Gdiplus::Graphics(dc).DrawImage(&image, 0, 0);
		EndPaint(h, &ps);
		e.dirty = false;
		return 0;
	}
	case WM_TIMER: e.sync(); break;
	case WM_LBUTTONDOWN:
		SetCapture(h);
		e.down(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
		break;
	case WM_MOUSEMOVE: e.move(GET_X_LPARAM(lp), GET_Y_LPARAM(lp)); break;
	case WM_LBUTTONUP:
		e.finish();
		if (GetCapture() == h) ReleaseCapture();
		break;
	case WM_CAPTURECHANGED: e.finish(); break;
	case WM_SETCURSOR:
		SetCursor(LoadCursor(nullptr, IDC_HAND));
		return TRUE;
	default: return CallWindowProcW(e.original, h, msg, wp, lp);
	}
	if (e.window && e.dirty) InvalidateRect(h, nullptr, FALSE);
	return 0;
}
#else
bool Editor::attach(const clap_window &w)
{
	if (!w.x11) return false;
	if (window) {
		XReparentWindow(display, window, w.x11, 0, 0);
		return true;
	}
	clock = static_cast<const clap_host_timer_support *>(view.host->get_extension(view.host, CLAP_EXT_TIMER_SUPPORT));
	if (!clock || !clock->register_timer(view.host, 25, &timerId)) return false;
	display = XOpenDisplay(nullptr);
	if (!display) return false;
	window = XCreateSimpleWindow(display, w.x11, 0, 0, width, height, 0, 0, 0);
	XSelectInput(display, window, ExposureMask | ButtonPressMask | ButtonReleaseMask |
		Button1MotionMask | StructureNotifyMask);
	return true;
}

Editor::~Editor()
{
	if (timerId != CLAP_INVALID_ID) clock->unregister_timer(view.host, timerId);
	if (display) XCloseDisplay(display);
}

void Editor::visible(bool show)
{
	unsigned long info[] = {0, show ? 1ul : 0ul};
	auto atom = XInternAtom(display, "_XEMBED_INFO", False);
	XChangeProperty(display, window, atom, atom, 32, PropModeReplace,
		reinterpret_cast<unsigned char *>(info), 2);
	if (show) XMapWindow(display, window);
	else XUnmapWindow(display, window);
	XFlush(display);
}

void Editor::tick()
{
	if (!window) return;
	while (XPending(display)) {
		XEvent ev;
		XNextEvent(display, &ev);
		switch (ev.type) {
		case DestroyNotify: window = 0; finish(); return;
		case Expose: dirty = true; break;
		case ButtonPress: if (ev.xbutton.button == 1) down(ev.xbutton.x, ev.xbutton.y); break;
		case ButtonRelease: if (ev.xbutton.button == 1) finish(); break;
		case MotionNotify: move(ev.xmotion.x, ev.xmotion.y); break;
		}
	}
	sync();
	if (!dirty) return;
	auto *surface = cairo_xlib_surface_create(display, window, DefaultVisual(display, DefaultScreen(display)), width, height);
	auto *g = cairo_create(surface);
	cairo_push_group(g);
	Canvas c{g};
	draw(c);
	cairo_pop_group_to_source(g);
	cairo_paint(g);
	cairo_destroy(g);
	cairo_surface_destroy(surface);
	XFlush(display);
	dirty = false;
}

const clap_plugin_timer_support timer{[](const clap_plugin *p, clap_id id) {
	auto *e = ui(p).editor;
	if (e && e->timerId == id) e->tick();
}};
#endif

namespace {
constexpr Ink cyan = 0xff52edff, white = 0xffecf5ff, muted = 0xff92aeca;
constexpr double tau = 6.283185307179586;

struct View {
	double cy, sy, cp, sp;
	Point project(Point v) const
	{
		double z = v.z * cy - v.x * sy;
		return {250 + v.x * cy + v.z * sy, 255 - v.y * cp + z * sp, z * cp + v.y * sp};
	}
};

void head(Canvas &c, const View &view)
{
	// Horizontal sections from crown to chin. The forward arc includes
	// the bridge, tip and wings of the nose.
	struct Section { double y, side, front, back, nose; };
	constexpr Section rows[] = {
		{68, 0, -4, 4, 0}, {66, 15, 14, 22, 0}, {60, 28, 28, 36, 0},
		{50, 38, 40, 48, 0}, {39, 44, 47, 55, 0}, {27, 47, 50, 60, 0},
		{16, 48, 52, 62, 1}, {10, 48, 49, 62, 5}, {3, 47, 48, 61, 10},
		{-5, 46, 50, 58, 14}, {-12, 44, 50, 53, 19}, {-17, 43, 50, 49, 10},
		{-20, 42, 51, 46, 2}, {-27, 40, 53, 39, 0}, {-31, 39, 51, 34, 0},
		{-36, 37, 52, 29, 0}, {-43, 35, 49, 22, 0}, {-53, 28, 50, 6, 0},
		{-62, 18, 49, -20, 0}, {-65, 9, 46, -32, 0}, {-66, 0, 39, -39, 0}
	};
	auto edge = [&](Point a, Point b, bool accent = false) {
		double depth = a.z + b.z;
		Ink color = depth < -24 ? 0x3048bfe0 : depth < 8 ? 0x9865d4ff : 0xca44e8fb;
		if (accent && depth > -20) color = 0xffadfcff;
		c.line(a.x, a.y, b.x, b.y, color, accent ? 1.45f : .88f);
	};
	constexpr int sides = 32;
	Point prev[sides + 1]{};
	int row = 0;
	for (const auto &r : rows) {
		Point last{};
		for (int i = -sides/2; i <= sides/2; ++i) {
			double a = tau*i/sides, z = (r.back-r.front)/2 - (r.front+r.back)/2*std::cos(a);
			double x = r.side * std::sin(a);
			if (i == 0) z -= r.nose * 1.12;
			if (std::abs(i) == 1) z -= r.nose * .26;
			if (std::abs(i) == 2 && row == 8) z += 4;
			auto pt = view.project({x*1.22, r.y*1.28, z*1.22});
			if (i > -sides/2) edge(last, pt);
			auto &above = prev[i+sides/2];
			if (row && i < sides/2) edge(above, pt, !i);
			above = last = pt;
		}
		++row;
	}
	for (int side : {-1, 1}) {
		// Ear rim, inner fold and lobe.
		for (int fold = 0; fold < 2; ++fold) {
			Point last{};
			for (int i = 0; i <= 18; ++i) {
				double a = i*tau/18, y = std::cos(a);
				auto pt = view.project({side*(62 + y*3 + std::sin(a)*3 - fold),
					(21 - 7*fold)*y - 2, (12 - 6*fold)*std::sin(a) + 4*y});
				if (i) edge(last, pt, true);
				last = pt;
			}
		}
		auto ear = view.project({side*92., -12, 0});
		c.dot(ear.x, ear.y, 10, 0xee102138);
		c.text(ear.x, ear.y, side < 0 ? "L" : "R", 12, cyan, 1);
	}
}

void scene(Canvas &c, const View &view, Point source)
{
	for (int j = 0; j < 2; ++j) {
		for (int i = 0; i < 120; ++i) {
			double a = tau*i/120;
			auto ring = [&](double t, double r) { return view.project({r*std::sin(t), 0, -r*std::cos(t)}); };
			auto p = ring(a, 171);
			if ((p.z > 0) != bool(j)) continue;
			auto q = ring(a+tau/120, 171);
			auto tick = ring(a, i%10 ? 175 : 182);
			c.line(p.x,p.y,q.x,q.y, j ? 0xb59189ff : 0x576e73d4, 1.25f);
			c.line(p.x,p.y,tick.x,tick.y,i%10 ? 0x69677edc : 0xffa899ff);
		}
		if (!j) head(c, view);
	}
	auto front = view.project({0,0,-171});
	c.dot(front.x,front.y,4,cyan);
	c.text(front.x,front.y-15,"FRONT",11,cyan,1);
	auto pt = view.project(source);
	auto ground = view.project({source.x,0,source.z});
	c.line(pt.x,pt.y,ground.x,ground.y,0x978578ff);
	c.line(250,255,pt.x,pt.y,0xcaff5678,1.6f);
	for (int i = 20; i >= 9; i -= 2) c.dot(pt.x,pt.y,i,0x10ff2856);
	c.dot(pt.x,pt.y,11,0xaaff5374,1);
	c.dot(pt.x,pt.y,8,0xff091223);
	c.dot(pt.x,pt.y,7,0xffff315e,pt.z >= 0 ? 0 : 3);
	if (pt.z >= 0) c.dot(pt.x,pt.y,3,0xffffc1cd);
}
} // namespace

void Editor::draw(Canvas &c)
{
	c.rect(0,0,width,height,0xff070e1d);
	for (int i = 0; i < 11; ++i)
		c.dot(250,255,218-12*i,0x071581aa);
	for (int x = 10; x < 500; x += 20)
		for (int y = 15; y < 465; y += 20)
			c.dot(x,y,.85f,0x48487194);
	for (int i = 0; i < 5; ++i) {
		int h = 4 + (i == 2 ? 15 : i == 0 || i == 4 ? 1 : 7);
		c.rect(25+i*6,31-h/2,3,h,cyan);
	}
	c.text(62,30,"SIMPLE BINAURAL",17,white);
	c.text(477,30,spatial ? "3D  /  SOURCE" : "MONO  /  INACTIVE",12,spatial ? cyan : 0xffffac86,2);
	View view{std::cos(yaw), std::sin(yaw), std::cos(pitch), std::sin(pitch)};
	const double radius = previewRadius(values[kDistance]);
	scene(c,view,position(values[kAzimuth],values[kElevation],radius));
	c.text(22,476,"Drag to orbit",13,muted);
	c.dot(312,476,4,0xffff4167);
	c.text(322,476,"Near side",12,muted);
	c.dot(408,476,4,0xffff4167,2);
	c.text(418,476,"Far side",12,muted);
	c.rect(500,0,340,height,0xff101a2d);
	c.rect(500,0,1,height,0xff263c55);
	c.text(start-2,32,"SOURCE CONTROLS",12,cyan);
	c.line(start,55,end,55,0xff273952);
	const char *labels[] = {"Azimuth","Elevation","Distance","Room","Quality"};
	for (int i = 0; i < kParamCount; ++i) {
		int y = top + i*step;
		c.text(start-2,y-29,labels[i],16,white);
		if (i == kQuality) {
			const char *levels[] = {"Low","Medium","High"};
			for (int k = 0; k < 3; ++k) {
				int x = start + 91*k;
				bool on = k == int(values[i]);
				c.rect(x,y-14,89,34,on ? cyan : 0xff202f49);
				c.text(x+44,y+3,levels[k],14,on ? 0xff0a1930 : muted,1);
			}
			continue;
		}
		char label[64];
		params->value_to_text(plugin,i,values[i],label,sizeof(label));
		c.text(end+2,y-29,label,16,cyan,2);
		double u = (values[i]-lo[i])/(hi[i]-lo[i]);
		int pos = start + int(std::round(u*(end-start)));
		c.rect(start,y-2,end-start,4,0xff314562);
		c.rect(start,y-2,pos-start,4,cyan);
		if (i < 2) c.rect((start+end)/2,y-6,1,12,muted);
		c.dot(pos,y,drag == i ? 13 : 10,0x3659edff);
		c.dot(pos,y,6,cyan);
		c.dot(pos,y,3,white);
	}
}
}
