#include "notice.h"

#include "aeron/aeron.h"
#include "aeron/scene/draw_list2d.h"
#include "aeron/scene/text2d.h"
#include "aeron/time.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define NOTICE_US 2000000u
#define NOTICE_LINE 0.3f        /* the top, as a fraction of the height */
#define NOTICE_CAP_HEIGHT 14.6f /* a capital letter, in pixels at 1080p */
#define FONT_CAP_HEIGHT 55.0f   /* the same in the font's picture */
#define NOTICE_PAD_X 12.0f      /* the room around the text, at 1080p */
#define NOTICE_PAD_Y 6.0f
#define NOTICE_CORNER 5.0f

static struct {
	const AeronFontAtlas* font;
	AeronDrawList2D* list;
	AeronRenderTarget* target;
	char text[64];
	uint64_t until_us; /* 0 before the first frame that shows it */
	AeronRectI rect;   /* where it goes, in logical units */
	/* The frame that it was drawn for, in pixels and in logical units. */
	int pixels_w, pixels_h, logical_w, logical_h;
} g_notice;

void XwaNotice_Hide(void) {
	if (g_notice.target)
		Aeron_DestroyRenderTarget(g_notice.target);
	g_notice.target = NULL;
	g_notice.text[0] = 0;
	g_notice.until_us = 0;
}

void XwaNotice_Init(const AeronFontAtlas* font) { g_notice.font = font; }

void XwaNotice_Shutdown(void) {
	XwaNotice_Hide();
	AeronDrawList_Destroy(g_notice.list);
	memset(&g_notice, 0, sizeof g_notice);
}

void XwaNotice_Show(const char* text) {
	XwaNotice_Hide();
	if (g_notice.font)
		snprintf(g_notice.text, sizeof g_notice.text, "%s", text);
}

/* Draws the text on a dark box into a target of the size in pixels that the
 * box has in the window, so it isn't resampled. */
static bool XwaNotice_Draw(const AeronRectI* content, int logical_w, int logical_h) {
	const float scale = fminf((float)content->height / 1080.0f, (float)content->width / 1440.0f);
	const AeronTextStyle style = {
		.font = g_notice.font,
		.scale = NOTICE_CAP_HEIGHT * scale / FONT_CAP_HEIGHT,
		.tint = { 0.83f, 0.83f, 0.83f, 1.0f },
		.shadow = { 0.0f, 0.0f, 0.0f, 1.0f },
		.filter = AERON_BLIT2D_FILTER_LINEAR,
		.mip_bias = -0.75f, /* as in ui.c */
	};
	const float to_logical = (float)logical_h / (float)content->height;
	const float box_w = AeronText_MeasureWidth(&style, g_notice.text, -1) + 2.0f * NOTICE_PAD_X * scale;
	const float box_h = AeronText_LineHeight(&style) + 2.0f * NOTICE_PAD_Y * scale;
	AeronRectI* rect = &g_notice.rect;
	rect->width = (int)ceilf(box_w * to_logical);
	rect->height = (int)ceilf(box_h * to_logical);
	rect->x = (logical_w - rect->width) / 2;
	rect->y = (int)(NOTICE_LINE * (float)logical_h);
	const int width = rect->width * content->width / logical_w;
	const int height = rect->height * content->height / logical_h;
	if (width <= 0 || height <= 0)
		return false;

	if (g_notice.target)
		Aeron_DestroyRenderTarget(g_notice.target);
	g_notice.target = Aeron_CreateRenderTarget(&(AeronRenderTargetDesc) {
		.width = width,
		.height = height,
		.format = AERON_TEXTURE_FORMAT_RGBA8_SRGB,
		.debug_name = "xwa.notice",
	});
	if (!g_notice.list)
		g_notice.list = AeronDrawList_Create(128);
	if (!g_notice.target || !g_notice.list)
		return false;
	AeronDrawList_Begin(g_notice.list, g_notice.target, width, height, AERON_DRAWLIST2D_CLEAR, NULL);
	AeronDrawList_AddRRect(g_notice.list, &(AeronDrawList2DRRect) {
											  .dst_w = (float)width,
											  .dst_h = (float)height,
											  .radius_px = NOTICE_CORNER * scale,
											  .soft_px = 1.0f,
											  .fill_top = { 0.004f, 0.004f, 0.004f, 0.9f },
											  .fill_bottom = { 0.004f, 0.004f, 0.004f, 0.9f },
										  });
	AeronText_Draw(g_notice.list, &style, (float)width * 0.5f, NOTICE_PAD_Y * scale, AERON_TEXT_CENTER,
				   g_notice.text, -1, NULL);
	AeronCommandBuffer* command = Aeron_AcquireCommandBuffer();
	if (!command)
		return false;
	AeronDrawList_Render(g_notice.list, command);
	g_notice.pixels_w = content->width;
	g_notice.pixels_h = content->height;
	g_notice.logical_w = logical_w;
	g_notice.logical_h = logical_h;
	return Aeron_SubmitCommandBuffer(command) != 0;
}

void XwaNotice_Frame(void) {
	if (!g_notice.text[0])
		return;
	/* The two seconds start here, because what the shortcut did can take a while. */
	const uint64_t now = Aeron_NowUs();
	if (!g_notice.until_us)
		g_notice.until_us = now + NOTICE_US;
	if (now >= g_notice.until_us) {
		XwaNotice_Hide();
		return;
	}
	AeronRectI content;
	int logical_w, logical_h;
	if (!Aeron_GetContentPixelRect(&content) || !Aeron_GetLogicalSize(&logical_w, &logical_h) ||
		content.width <= 0 || content.height <= 0)
		return;
	if ((!g_notice.target || content.width != g_notice.pixels_w || content.height != g_notice.pixels_h ||
		 logical_w != g_notice.logical_w || logical_h != g_notice.logical_h) &&
		!XwaNotice_Draw(&content, logical_w, logical_h)) {
		Aeron_LogWarn("xwa", "cannot draw the notice '%s'", g_notice.text);
		XwaNotice_Hide();
		return;
	}
	Aeron_SubmitTextureLayer(&(AeronTextureLayerDesc) {
		.texture = Aeron_RenderTargetGetTexture(g_notice.target),
		.logical_rect = g_notice.rect,
		.blend_mode = AERON_LAYER_BLEND_PREMULTIPLIED,
		.color_space = AERON_COLOR_SPACE_LINEAR_DISPLAY,
	});
}
