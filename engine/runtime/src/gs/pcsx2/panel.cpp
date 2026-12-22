// Part of ps2-native-recomp, GPL-3.0-or-later.
// Our quick menu and messages over the shown picture. PCSX2's devices draw their own on-screen text with Dear ImGui at the end of every
// present (RenderImGui: textured triangles, alpha blended, in window pixels). Dear ImGui is not here; this file answers in its place with
// one rectangle that carries our panel's picture, so no file of PCSX2 is changed for it.
#include "gs/pcsx2/pcsx2_gs.hpp"

#include "GS/Renderers/Common/GSDevice.h"
#include "GS/Renderers/Common/GSRenderer.h"
#include "ImGui/ImGuiManager.h"
#include "imgui.h"

#include <cstring>
#include <vector>

namespace ps2::gs::pcsx2 {

namespace {

struct Panel
{
	std::vector<std::uint32_t> pixels; // kept, so that a lost graphics device gets the panel back and the same picture is not uploaded twice
	std::uint32_t width = 0, height = 0, x = 0, y = 0;
	GSTexture* texture = nullptr;
	bool on = false;
} g_panel;

// Pictures between two of the game's: the picture before the shown one, laid over it half transparent.
GSTexture* g_previous = nullptr;
float g_previous_strength = 0;

void drop_previous()
{
	if (g_previous)
		g_gs_device->Recycle(g_previous);
	g_previous = nullptr;
}

void drop_texture()
{
	if (g_panel.texture)
		g_gs_device->Recycle(g_panel.texture);
	g_panel.texture = nullptr;
}

void upload()
{
	const int width = static_cast<int>(g_panel.width), height = static_cast<int>(g_panel.height);
	if (g_panel.texture && (g_panel.texture->GetWidth() != width || g_panel.texture->GetHeight() != height))
		drop_texture();
	if (!g_panel.texture)
		g_panel.texture = g_gs_device->CreateTexture(width, height, 1, GSTexture::Format::Color);
	if (g_panel.texture && !g_panel.texture->Update(GSVector4i(0, 0, width, height), g_panel.pixels.data(), width * 4))
		drop_texture();
}

} // namespace

// Between two presents, on the drawing thread. The picture goes to the graphics card only when it is another one.
void set_panel(const std::uint32_t* rgba, std::uint32_t width, std::uint32_t height, std::uint32_t x, std::uint32_t y)
{
	g_panel.on = rgba && width && height && g_gs_device && width <= g_gs_device->GetMaxTextureSize() && height <= g_gs_device->GetMaxTextureSize();
	if (!g_panel.on)
		return;
	g_panel.x = x;
	g_panel.y = y;
	const std::size_t count = static_cast<std::size_t>(width) * height;
	if (g_panel.texture && g_panel.width == width && g_panel.height == height && !std::memcmp(g_panel.pixels.data(), rgba, count * 4))
		return;
	g_panel.pixels.assign(rgba, rgba + count);
	g_panel.width = width;
	g_panel.height = height;
	upload();
}

// Right before a vsync: the shown picture becomes the one before.
void keep_previous()
{
	GSTexture* shown = g_gs_device->GetCurrent();
	if (!shown)
		return drop_previous();
	if (g_previous && g_previous->GetSize() != shown->GetSize())
		drop_previous();
	if (!g_previous)
		g_previous = g_gs_device->CreateRenderTarget(shown->GetSize(), GSTexture::Format::Color, false);
	GSTexture* tiny = g_previous ? g_gs_device->CreateRenderTarget(1, 1, GSTexture::Format::Color, false) : nullptr;
	if (!tiny)
		return drop_previous();
	const GSVector4 all(0.0f, 0.0f, 1.0f, 1.0f);
	g_gs_device->StretchRect(shown, all, g_previous, GSVector4(g_previous->GetRect()), ShaderConvert::TRANSPARENCY_FILTER, Nearest); // opaque
	g_gs_device->StretchRect(g_previous, all, tiny, GSVector4(tiny->GetRect()), ShaderConvert::COPY, Nearest); // read once: from here on every API has it ready to be read
	g_gs_device->Recycle(tiny);
}

void set_previous(float strength) { g_previous_strength = strength; }

} // namespace ps2::gs::pcsx2

using namespace ps2::gs::pcsx2;

// Before the device goes: its textures go with it.
void ImGuiManager::Shutdown(bool)
{
	drop_texture();
	drop_previous();
}

// In a new device, after the old one was lost while the panel was up.
bool ImGuiManager::Initialize()
{
	if (g_panel.on)
		upload();
	return true;
}

namespace {

struct Rectangle
{
	ImDrawVert corners[4];
	ImDrawCmd command;
	ImDrawList list;
};

void place(Rectangle& r, GSTexture* texture, const GSVector4& at, const GSVector4& uv, float alpha)
{
	static ImDrawIdx order[6] = {0, 1, 2, 2, 1, 3};
	const unsigned color = 0x00FFFFFFu | static_cast<unsigned>(alpha * 255.0f + 0.5f) << 24;
	for (int i = 0; i < 4; i++)
		r.corners[i] = {{i & 1 ? at.z : at.x, i & 2 ? at.w : at.y}, {i & 1 ? uv.z : uv.x, i & 2 ? uv.w : uv.y}, color};
	r.command.ClipRect = {at.x, at.y, at.z, at.w};
	r.command.ElemCount = 6;
	r.command.TextureID = reinterpret_cast<ImTextureID>(texture->GetNativeHandle());
	r.list.CmdBuffer = {1, &r.command};
	r.list.IdxBuffer = {6, order};
	r.list.VtxBuffer = {4, r.corners};
}

} // namespace

const ImDrawData* ImGui::GetDrawData()
{
	static Rectangle previous, panel;
	static ImDrawList* lists[2];
	static ImDrawData data;
	int count = 0;
	if (g_previous && g_previous_strength > 0.004f)
	{
		GSVector4 uv, rect;
		GSRenderer::LastRects(uv, rect);
		place(previous, g_previous, rect, uv, g_previous_strength);
		lists[count++] = &previous.list;
	}
	if (g_panel.on && g_panel.texture)
	{
		const float x0 = static_cast<float>(g_panel.x), y0 = static_cast<float>(g_panel.y);
		const GSVector4 at(x0, y0, x0 + static_cast<float>(g_panel.width), y0 + static_cast<float>(g_panel.height));
		place(panel, g_panel.texture, at, GSVector4(0.0f, 0.0f, 1.0f, 1.0f), 1.0f);
		lists[count++] = &panel.list;
	}
	data.CmdListsCount = count;
	data.CmdLists = {count, lists};
	return &data;
}
