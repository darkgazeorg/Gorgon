//Tests drawing with depth and vertical synchronization on an actual window.
//
//Usage: DepthVSync [depth|resize|vsync] [seconds]
//  depth  : draws a box for each case. All boxes should be completely green, any red is an error
//  resize : same as depth, while resizing the window. Depth buffer is recreated with the window
//  vsync  : measures the frame rate of each VSync mode while switching between them, without a frame rate
//           limit. On should match the refresh rate of the display. Others should be higher if the display
//           system supports them. Present mode in use is logged by Vulkan.

#include <Gorgon/Window.h>
#include <Gorgon/Main.h>
#include <Gorgon/GL.h>
#include <Gorgon/Gaming/Layer.h>
#include <Gorgon/Graphics/Layer.h>
#include <Gorgon/Graphics/Texture.h>

#ifdef GORGON_GL_VULKAN
#	include <Gorgon/GL/Vulkan.h>
#endif

#include <chrono>
#include <iostream>
#include <memory>
#include <string>

using namespace Gorgon;
using Geometry::Point3D;
using Geometry::Rectanglef;
using Graphics::RGBAf;
using TT = Graphics::TextureTarget;

static const RGBAf Red(1.f, 0.f, 0.f, 1.f), Green(0.f, 1.f, 0.f, 1.f), Invisible(1.f, 0.f, 0.f, 0.f);

/// Boxes are placed on a grid of 5 x 2
static Rectanglef Box(int index) {
	return {20.f + index % 5 * 120, 20.f + index / 5 * 120, 100.f, 100.f};
}

struct DepthScene {
	DepthScene(Window &wind) : clipped(Geometry::Bounds(260, 140, 360, 240)) {
		//left half is invisible red, right half is green
		Containers::Image image({64, 64}, Graphics::ColorMode::RGBA);

		for(int y = 0; y < 64; y++) {
			for(int x = 0; x < 64; x++) {
				image(x, y, 0) = x < 32 ? 255 : 0;
				image(x, y, 1) = x < 32 ? 0 : 255;
				image(x, y, 2) = 0;
				image(x, y, 3) = x < 32 ? 0 : 255;
			}
		}

		half = std::make_unique<Graphics::TextureImage>(image);

		wind.Add(bottom);
		wind.Add(flat);
		wind.Add(top);
		wind.Add(clipped);
		wind.Add(gaming);

		clipped.EnableClipping();

		//0. smaller z is closer regardless of the order
		bottom.Draw(-.5f, Box(0), Green);
		bottom.Draw(.5f, Box(0), Red);

		//1. the last one is visible if z is the same
		bottom.Draw(.3f, Box(1), Red);
		bottom.Draw(.3f, Box(1), Green);

		//2. invisible fill does not hide what is drawn behind it later
		bottom.Draw(.9f, Box(2), Red);
		bottom.Draw(-.9f, Box(2), Invisible);
		bottom.Draw(.5f, Box(2), Green);

		//3. same with the invisible pixels of a texture, visible ones should still hide red
		auto r = Box(3);
		bottom.Draw(*half, Point3D(r.TopLeft(), -.9f), Point3D(r.TopRight(), -.9f), Point3D(r.BottomRight(), -.9f), Point3D(r.BottomLeft(), -.9f));
		bottom.Draw(.5f, Rectanglef(r.X, r.Y, 50, 100), Green);
		bottom.Draw(.5f, Rectanglef(r.X + 50, r.Y, 50, 100), Red);
		bottom.Draw(-.95f, Rectanglef(r.X + 47, r.Y, 6, 100), Green); //texture is filtered, hide the blended pixels

		//4. every corner has its own z. Red is closer on the right, where another green is over it
		r = Box(4);
		bottom.Draw(-.9f, Rectanglef(r.X + 49, r.Y, 51, 100), Green);
		bottom.Draw(Point3D(r.TopLeft(), -.5f), Point3D(r.TopRight(), .5f), Point3D(r.BottomRight(), .5f), Point3D(r.BottomLeft(), -.5f), Green);
		bottom.Draw(Point3D(r.TopLeft(), .5f), Point3D(r.TopRight(), -.5f), Point3D(r.BottomRight(), -.5f), Point3D(r.BottomLeft(), .5f), Red);

		//5. z only orders surfaces of the same layer, first half is over a layer that has depth with a layer that
		//   does not have, the other half with a layer that has
		r = Box(5);
		bottom.Draw(-.9f, r, Red);
		flat.Draw(Rectanglef(r.X, r.Y, 50, 100), Green);
		top.Draw(.9f, Rectanglef(r.X + 50, r.Y, 50, 100), Green);

		//6. out of -1 to 1 range is not displayed
		bottom.Draw(.5f, Box(6), Green);
		bottom.Draw(-1.5f, Box(6), Red);
		bottom.Draw(1.5f, Box(6), Red);

		//7. clipped layer
		clipped.Draw(-.5f, Rectanglef(-10, -10, 120, 120), Green);
		clipped.Draw(.5f, Rectanglef(-10, -10, 120, 120), Red);

		//8. z has no effect on masks: only alpha is used, the second one is behind but should still empty the mask
		top.Draw(.5f, Box(8), Green);
		top.NewMask();
		top.SetDrawMode(TT::ToMask);
		top.Draw(-.9f, Box(8), RGBAf(1.f, 1.f, 1.f, 1.f));
		top.Draw(.9f, Box(8), RGBAf(1.f, 1.f, 1.f, 0.f));
		top.SetDrawMode(TT::UseMask);
		top.Draw(-.5f, Box(8), Red);
		top.SetDrawMode(TT::Normal);

		//9. gaming layer
		gaming.Draw(-.5f, Box(9), Green);
		gaming.Draw(.5f, Box(9), Red);
	}

	Graphics::Layer bottom, flat, top, clipped;
	Gaming::Layer gaming;
	std::unique_ptr<Graphics::TextureImage> half;
};

static double Since(std::chrono::steady_clock::time_point start) {
	return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

static void RunDepth(Window &wind, bool resize, double seconds) {
	auto start = std::chrono::steady_clock::now();
	int step = -1;

	while(!wind.IsClosed() && Since(start) < seconds) {
		int newstep = int(Since(start) * 2);

		if(resize && newstep != step) {
			step = newstep;

			//all of the boxes fit into every size
			wind.Resize(step % 2 ? Geometry::Size{620, 260} : Geometry::Size{800, 500});
		}

		Gorgon::NextFrame();
	}
}

static void RunVSync(Window &wind, double seconds) {
	SetFrameRateLimit(0);

	const std::pair<VSync, const char *> modes[] = {
		{VSync::On, "On"}, {VSync::Mailbox, "Mailbox"}, {VSync::Off, "Off"}, {VSync::On, "On again"}
	};

	for(auto &mode : modes) {
		SetVSync(mode.first);

		//let the new mode take effect
		for(int i = 0; i < 10 && !wind.IsClosed(); i++) Gorgon::NextFrame();

		auto start = std::chrono::steady_clock::now();
		int frames = 0;

		while(!wind.IsClosed() && Since(start) < seconds / 4) {
			Gorgon::NextFrame();
			frames++;
		}

		if(wind.IsClosed()) return;

		std::cout << mode.second << ": " << int(frames / Since(start)) << " fps" << std::endl;
	}
}

static int Run(int argc, char **argv) {
	std::string mode = argc > 1 ? argv[1] : "depth";
	double seconds = argc > 2 ? std::stod(argv[2]) : 5;

	if(mode != "depth" && mode != "resize" && mode != "vsync") {
		std::cerr << "Usage: DepthVSync [depth|resize|vsync] [seconds]" << std::endl;
		return 1;
	}

	Gorgon::Initialize("DepthVSync");
	GL::log.InitializeConsole();

	Window wind({620, 260}, "DepthVSync");
	Graphics::Initialize();

	DepthScene scene(wind);

	if(mode == "vsync")
		RunVSync(wind, seconds);
	else
		RunDepth(wind, mode == "resize", seconds);

	return 0;
}

int main(int argc, char **argv) {
	int ret = Run(argc, argv);

#ifdef GORGON_GL_VULKAN
	GL::Shutdown();
#endif

	return ret;
}
