#pragma once
#include <new>
#ifdef _WIN32
#include <windows.h>
#include <windowsx.h>
#include <gdiplus.h>
#else
#include <cairo/cairo-xlib.h>
#include <X11/Xatom.h>
#endif

namespace sbn {
using Ink = unsigned;
#ifdef _WIN32
struct Canvas {
	Gdiplus::Graphics g;
	Gdiplus::FontFamily family{L"Segoe UI"};
	explicit Canvas(Gdiplus::Bitmap *image) : g(image)
	{
		g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
		g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
	}
	void line(float x, float y, float u, float v, Ink col, float w = 1)
	{
		Gdiplus::Pen p(col, w);
		g.DrawLine(&p, x, y, u, v);
	}
	void rect(float x, float y, float w, float h, Ink col)
	{
		Gdiplus::SolidBrush b(col);
		g.FillRectangle(&b, x, y, w, h);
	}
	void dot(float x, float y, float r, Ink col, float w = 0)
	{
		if (w) {
			Gdiplus::Pen p(col, w);
			g.DrawEllipse(&p, x-r, y-r, 2*r, 2*r);
		} else {
			Gdiplus::SolidBrush b(col);
			g.FillEllipse(&b, x-r, y-r, 2*r, 2*r);
		}
	}
	void text(float x, float y, const char *str, float size, Ink col, int align = 0)
	{
		wchar_t label[128]{};
		MultiByteToWideChar(CP_UTF8, 0, str, -1, label, 128);
		Gdiplus::Font font(&family, size, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
		Gdiplus::SolidBrush brush(col);
		Gdiplus::StringFormat fmt;
		fmt.SetAlignment(Gdiplus::StringAlignment(align));
		fmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);
		g.DrawString(label, -1, &font, Gdiplus::PointF(x, y), &fmt, &brush);
	}
};
#else
struct Canvas {
	cairo_t *g;
	void color(Ink c)
	{
		cairo_set_source_rgba(g, ((c >> 16) & 255)/255., ((c >> 8) & 255)/255., (c & 255)/255., (c >> 24)/255.);
	}
	void line(double x, double y, double u, double v, Ink col, double w = 1)
	{
		color(col);
		cairo_set_line_width(g, w);
		cairo_move_to(g, x, y);
		cairo_line_to(g, u, v);
		cairo_stroke(g);
	}
	void rect(double x, double y, double w, double h, Ink col)
	{
		color(col);
		cairo_rectangle(g, x, y, w, h);
		cairo_fill(g);
	}
	void dot(double x, double y, double r, Ink col, double w = 0)
	{
		color(col);
		cairo_new_sub_path(g);
		cairo_arc(g, x, y, r, 0, 6.28318531);
		if (w) {
			cairo_set_line_width(g, w);
			cairo_stroke(g);
		} else cairo_fill(g);
	}
	void text(double x, double y, const char *str, double size, Ink col, int align = 0)
	{
		color(col);
		cairo_select_font_face(g, "sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
		cairo_set_font_size(g, size * .94);
		cairo_text_extents_t t;
		cairo_text_extents(g, str, &t);
		cairo_move_to(g, x - t.x_advance * align / 2, y - t.y_bearing / 2);
		cairo_show_text(g, str);
	}
};
#endif
}
