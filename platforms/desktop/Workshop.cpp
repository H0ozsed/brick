/*
 Copyright (c) 2026 Ethaniel

 Permission is hereby granted, free of charge, to any person obtaining a copy of
 this software and associated documentation files (the "Software"), to deal in
 the Software without restriction, including without limitation the rights to
 use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies
 of the Software, and to permit persons to whom the Software is furnished to do
 so, subject to the following conditions:

 The above copyright notice and this permission notice shall be included in all
 copies or substantial portions of the Software.

 THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 SOFTWARE.
 */

#include "Workshop.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cctype>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>

#include <glm/gtc/matrix_transform.hpp>

#include <evan/Engine.hpp>

#include <utility/event/keyboard_event.hpp>
#include <utility/event/mouse_button_event.hpp>
#include <utility/event/mouse_motion_event.hpp>
#include <utility/event/mouse_wheel_event.hpp>
#include <utility/graphic/mesh.hpp>
#include <utility/graphic/vertex.hpp>

#include "scripting/Services.hpp"

namespace app::desktop
{
	namespace
	{
		/// A colour of the palette, with its French name for the status.
		struct PaletteColor {
			std::uint32_t rgb;
			const char *name;
		};

		constexpr std::array<PaletteColor, 6> Palette { {
			{ 0xc91a09, "rouge" },
			{ 0x0055bf, "bleu" },
			{ 0xf2cd37, "jaune" },
			{ 0x237841, "vert" },
			{ 0xf4f4f4, "blanc" },
			{ 0x1b2a34, "noir" },
		} };

		constexpr std::uint32_t BaseColor = 0x5aa85a;

		/// Stud radius and height, in studs.
		constexpr float StudRadius = 0.3f;
		constexpr float StudHeight = 0.18f;
		constexpr int StudSegments = 8;

		/// Tallest construction accepted, in plates.
		constexpr int MaxHeight = 90;

		/// Most bricks a loaded build may hold.
		constexpr std::size_t MaxBricks = 2000;

		/// How long a placed brick takes to drop into place, in seconds.
		constexpr float DropTime = 0.28f;

		using utility::graphic::Color32Bit;
		using utility::graphic::VertexF;

		/// BRICK_FLIP_WINDING=1 turns every face inside out, for a renderer
		/// with the other front-face convention.
		bool flipWinding(void)
		{
			static const bool flip = [] {
				const char *value = std::getenv("BRICK_FLIP_WINDING");
				return value != nullptr && value[0] == '1';
			}();
			return flip;
		}

		Color32Bit shade(std::uint32_t rgb, float factor)
		{
			auto channel = [factor](std::uint32_t value) {
				return static_cast<std::uint8_t>(
					std::clamp(static_cast<float>(value) * factor, 0.0f,
							   255.0f));
			};
			return Color32Bit(channel((rgb >> 16) & 0xff),
							  channel((rgb >> 8) & 0xff), channel(rgb & 0xff),
							  255);
		}

		std::uint32_t mix(std::uint32_t a, std::uint32_t b, float t)
		{
			std::uint32_t result = 0;
			for (int shift = 0; shift <= 16; shift += 8) {
				const float ca = static_cast<float>((a >> shift) & 0xff);
				const float cb = static_cast<float>((b >> shift) & 0xff);
				result |= static_cast<std::uint32_t>(ca + (cb - ca) * t)
					<< shift;
			}
			return result;
		}

		/// Collects triangles; shaders/mesh.frag lights them.
		struct MeshBuilder {
			std::vector<VertexF> vertices;
			std::vector<std::uint32_t> indices;
			/// Written in the texture coordinates: x unlit, y ghost glow.
			glm::vec2 flags { 0.0f };

			void quad(const glm::vec3 &a, const glm::vec3 &b,
					  const glm::vec3 &c, const glm::vec3 &d,
					  const glm::vec3 &normal, Color32Bit color)
			{
				const auto first = static_cast<std::uint32_t>(vertices.size());
				for (const glm::vec3 &p: { a, b, c, d }) {
					vertices.emplace_back(
						utility::graphic::PositionF(p.x, p.y, p.z),
						utility::math::Vector<float, 3> { normal.x, normal.y,
														  normal.z },
						utility::math::Vector<float, 2> { flags.x, flags.y }, color);
				}
				// Counter-clockwise seen from outside, which evan draws as the
				// front face: the order is fixed from `normal`, so callers may
				// list the corners either way round.
				const bool outward =
					glm::dot(glm::cross(b - a, c - a), normal) >= 0.0f;
				if (outward != flipWinding()) {
					indices.insert(indices.end(),
								   { first, first + 1, first + 2, first,
									 first + 2, first + 3 });
				} else {
					indices.insert(indices.end(),
								   { first, first + 2, first + 1, first,
									 first + 3, first + 2 });
				}
			}

			/// Upright cylinder from `base`, with a top cap.
			void cylinder(const glm::vec3 &base, float radius, float height,
						  std::uint32_t rgb, int segments)
			{
				const glm::vec3 top		  = base + glm::vec3(0, height, 0);
				const Color32Bit color	  = shade(rgb, 1.0f);
				const float step		  = 6.2831853f / static_cast<float>(segments);
				for (int i = 0; i < segments; ++i) {
					const float a0 = static_cast<float>(i) * step;
					const float a1 = static_cast<float>(i + 1) * step;
					const glm::vec3 r0(std::cos(a0) * radius, 0,
									   std::sin(a0) * radius);
					const glm::vec3 r1(std::cos(a1) * radius, 0,
									   std::sin(a1) * radius);
					quad(base + r0, base + r1, top + r1, top + r0,
						 glm::normalize(r0 + r1), color);
					// The cap, as a thin quad from the centre.
					quad(top, top + r0, top + r1, top + r1, { 0, 1, 0 }, color);
				}
			}

			/// Box centred on `centre` with half sizes `half`.
			void box(const glm::vec3 &centre, const glm::vec3 &half,
					 std::uint32_t rgb)
			{
				const glm::vec3 lo = centre - half;
				const glm::vec3 hi = centre + half;
				// Top, sides and bottom get different light.
				quad({ lo.x, hi.y, lo.z }, { lo.x, hi.y, hi.z },
					 { hi.x, hi.y, hi.z }, { hi.x, hi.y, lo.z }, { 0, 1, 0 },
					 shade(rgb, 1.0f));
				quad({ lo.x, lo.y, hi.z }, { hi.x, lo.y, hi.z },
					 { hi.x, hi.y, hi.z }, { lo.x, hi.y, hi.z }, { 0, 0, 1 },
					 shade(rgb, 1.0f));
				quad({ hi.x, lo.y, lo.z }, { lo.x, lo.y, lo.z },
					 { lo.x, hi.y, lo.z }, { hi.x, hi.y, lo.z }, { 0, 0, -1 },
					 shade(rgb, 1.0f));
				quad({ hi.x, lo.y, hi.z }, { hi.x, lo.y, lo.z },
					 { hi.x, hi.y, lo.z }, { hi.x, hi.y, hi.z }, { 1, 0, 0 },
					 shade(rgb, 1.0f));
				quad({ lo.x, lo.y, lo.z }, { lo.x, lo.y, hi.z },
					 { lo.x, hi.y, hi.z }, { lo.x, hi.y, lo.z }, { -1, 0, 0 },
					 shade(rgb, 1.0f));
				quad({ lo.x, lo.y, lo.z }, { hi.x, lo.y, lo.z },
					 { hi.x, lo.y, hi.z }, { lo.x, lo.y, hi.z }, { 0, -1, 0 },
					 shade(rgb, 0.8f));
			}

			/// Stud standing on `base`.
			void stud(const glm::vec3 &base, std::uint32_t rgb)
			{
				cylinder(base, StudRadius, StudHeight, rgb, StudSegments);
			}

			utility::graphic::Mesh build(void) const
			{
				return utility::graphic::Mesh(vertices, indices);
			}
		};

		/// Mesh of a part, centred, width along x and depth along z.
		utility::graphic::Mesh partMesh(const brick::Part &part,
										std::uint32_t rgb, float grow,
										glm::vec2 flags = glm::vec2(0.0f))
		{
			MeshBuilder builder;
			builder.flags = flags;
			const float height =
				static_cast<float>(part.height) * brick::PlateHeight;
			const glm::vec3 half(static_cast<float>(part.width) * 0.5f,
								 height * 0.5f,
								 static_cast<float>(part.depth) * 0.5f);
			// A hair smaller than the cell so neighbours show a seam.
			const glm::vec3 size = half * grow - glm::vec3(0.01f, 0, 0.01f);
			int studRows		 = part.depth;
			switch (part.shape) {
				case brick::Shape::Round:
					builder.cylinder(glm::vec3(0, -size.y, 0), 0.48f,
									 size.y * 2.0f, rgb, 16);
					break;
				case brick::Shape::Slope: {
					const glm::vec3 lo = -size;
					const glm::vec3 hi = size;
					const float low	   = lo.y + brick::PlateHeight;
					const float ridge  = lo.z + 1.0f;
					const Color32Bit c = shade(rgb, 1.0f);
					builder.quad({ lo.x, lo.y, lo.z }, { hi.x, lo.y, lo.z },
								 { hi.x, lo.y, hi.z }, { lo.x, lo.y, hi.z },
								 { 0, -1, 0 }, c);
					builder.quad({ lo.x, lo.y, lo.z }, { lo.x, hi.y, lo.z },
								 { hi.x, hi.y, lo.z }, { hi.x, lo.y, lo.z },
								 { 0, 0, -1 }, c);
					builder.quad({ lo.x, hi.y, lo.z }, { lo.x, hi.y, ridge },
								 { hi.x, hi.y, ridge }, { hi.x, hi.y, lo.z },
								 { 0, 1, 0 }, c);
					builder.quad({ lo.x, hi.y, ridge }, { lo.x, low, hi.z },
								 { hi.x, low, hi.z }, { hi.x, hi.y, ridge },
								 glm::normalize(glm::vec3(0, 1, 0.8f)), c);
					builder.quad({ lo.x, lo.y, hi.z }, { hi.x, lo.y, hi.z },
								 { hi.x, low, hi.z }, { lo.x, low, hi.z },
								 { 0, 0, 1 }, c);
					for (const float x: { lo.x, hi.x }) {
						const glm::vec3 out(x < 0 ? -1.0f : 1.0f, 0, 0);
						builder.quad({ x, lo.y, lo.z }, { x, lo.y, hi.z },
									 { x, low, hi.z }, { x, low, lo.z }, out, c);
						builder.quad({ x, low, lo.z }, { x, low, hi.z },
									 { x, hi.y, ridge }, { x, hi.y, lo.z }, out,
									 c);
					}
					studRows = 1;
					break;
				}
				case brick::Shape::Tile:
					builder.box(glm::vec3(0), size, rgb);
					studRows = 0;
					break;
				case brick::Shape::Brick:
					builder.box(glm::vec3(0), size, rgb);
					break;
			}
			if (part.shape == brick::Shape::Round) {
				builder.stud(glm::vec3(0, half.y * grow, 0), rgb);
				return builder.build();
			}
			for (int x = 0; x < part.width; ++x) {
				for (int z = 0; z < studRows; ++z) {
					builder.stud(glm::vec3(static_cast<float>(x) + 0.5f - half.x,
										   half.y * grow,
										   static_cast<float>(z) + 0.5f
											   - half.z),
								 rgb);
				}
			}
			return builder.build();
		}

		/// Site mode: the same footprint drawn as a building material, from
		/// the colour of the plan (tools/plans.py): concrete, blockwork with
		/// mortar joints, plaster, glazing, steel posts, roof tiles, timber.
		utility::graphic::Mesh materialMesh(const brick::Part &part,
											std::uint32_t rgb, float grow,
											glm::vec2 flags)
		{
			MeshBuilder builder;
			builder.flags		 = flags;
			const float height	 = static_cast<float>(part.height) * brick::PlateHeight;
			const glm::vec3 half = glm::vec3(static_cast<float>(part.width) * 0.5f,
											 height * 0.5f,
											 static_cast<float>(part.depth) * 0.5f)
				* grow;
			const glm::vec3 size = half - glm::vec3(0.004f, 0, 0.004f);
			const std::uint32_t joint = 0xd8d2c4;

			if (part.shape == brick::Shape::Slope) {
				// Roof: slate-grey tiles in rows down the slope.
				if (rgb == 0x5d4037 || rgb == 0x455a64) {
					rgb = 0x7d838b;
				}
				const glm::vec3 lo = -size;
				const glm::vec3 hi = size;
				const float low	   = lo.y + brick::PlateHeight;
				const Color32Bit c = shade(rgb, 1.0f);
				builder.quad({ lo.x, lo.y, lo.z }, { hi.x, lo.y, lo.z },
							 { hi.x, lo.y, hi.z }, { lo.x, lo.y, hi.z }, { 0, -1, 0 }, c);
				builder.quad({ lo.x, lo.y, lo.z }, { lo.x, hi.y, lo.z },
							 { hi.x, hi.y, lo.z }, { hi.x, lo.y, lo.z }, { 0, 0, -1 }, c);
				builder.quad({ lo.x, hi.y, lo.z }, { lo.x, low, hi.z },
							 { hi.x, low, hi.z }, { hi.x, hi.y, lo.z },
							 glm::normalize(glm::vec3(0, 1, 0.5f)), c);
				builder.quad({ lo.x, lo.y, hi.z }, { hi.x, lo.y, hi.z },
							 { hi.x, low, hi.z }, { lo.x, low, hi.z }, { 0, 0, 1 }, c);
				for (const float x: { lo.x, hi.x }) {
					const glm::vec3 out(x < 0 ? -1.0f : 1.0f, 0, 0);
					builder.quad({ x, lo.y, lo.z }, { x, lo.y, hi.z }, { x, low, hi.z },
								 { x, low, lo.z }, out, c);
					builder.quad({ x, low, lo.z }, { x, low, hi.z }, { x, hi.y, lo.z },
								 { x, hi.y, lo.z }, out, c);
				}
				for (int row = 1; row < 5; ++row) {
					const float t = static_cast<float>(row) / 5.0f;
					const float z = lo.z + (hi.z - lo.z) * t;
					const float y = hi.y + (low - hi.y) * t + 0.02f;
					builder.box({ 0, y, z }, { size.x, 0.02f, 0.03f },
								mix(rgb, 0x000000, 0.25f));
				}
				return builder.build();
			}
			if (rgb == 0x7fb2ff) {
				// Glazing: a thin pane in a white frame.
				builder.box(glm::vec3(0), { size.x, size.y, 0.08f }, 0x9cc8f0);
				builder.box({ 0, size.y - 0.05f, 0 }, { size.x, 0.05f, 0.12f }, 0xf4f4f4);
				builder.box({ 0, -size.y + 0.05f, 0 }, { size.x, 0.05f, 0.12f }, 0xf4f4f4);
				return builder.build();
			}
			if (rgb == 0xf6b800) {
				// A steel post: an I-section-like column.
				builder.box(glm::vec3(0), { 0.22f, size.y, 0.22f }, 0xf6b800);
				builder.box(glm::vec3(0), { 0.38f, size.y, 0.06f }, 0xd9a100);
				return builder.build();
			}
			// The white architectural model: walls and slabs in light tones.
			std::uint32_t tone = rgb;
			if (rgb == 0xc1440e || rgb == 0xf4f4f4) {
				tone = 0xf3f2ee;	// walls
			} else if (rgb == 0x9e9e9e) {
				tone = 0xd9dadc;	// concrete slabs and footings
			} else if (rgb == 0x5d4037 || rgb == 0x455a64) {
				tone = 0x7d838b;	// roof
			} else if (rgb == 0x607d8b) {
				tone = 0xe4e7ea;	// cladding
			}
			builder.box(glm::vec3(0), size, tone);
			const bool blocks = false;
			if (blocks || rgb == 0x8d5a2b) {
				// Blockwork or timber: joints every stud along the long side
				// and one bed joint half-way up.
				const float o = 0.006f;
				for (const float side: { -1.0f, 1.0f }) {
					builder.box({ 0, 0, side * (size.z + o) }, { size.x, 0.018f, 0.004f },
								joint);
					builder.box({ side * (size.x + o), 0, 0 }, { 0.004f, 0.018f, size.z },
								joint);
					for (int i = 1; i < part.width; ++i) {
						const float x = -size.x + static_cast<float>(i);
						builder.box({ x, size.y * 0.5f, side * (size.z + o) },
									{ 0.018f, size.y * 0.5f, 0.004f }, joint);
					}
					for (int i = 1; i < part.depth; ++i) {
						const float z = -size.z + static_cast<float>(i);
						builder.box({ side * (size.x + o), -size.y * 0.5f, z },
									{ 0.004f, size.y * 0.5f, 0.018f }, joint);
					}
				}
			}
			return builder.build();
		}

		/// Site mode: bare earth with a gravel border instead of the studs.
		utility::graphic::Mesh terrainMesh(void)
		{
			MeshBuilder builder;
			const float s = static_cast<float>(brick::BaseSize);
			// A presentation plinth: a light board on a dark base.
			builder.box({ s * 0.5f, -brick::PlateHeight * 0.5f, s * 0.5f },
						{ s * 0.5f, brick::PlateHeight * 0.5f, s * 0.5f }, 0xe9e7e1);
			builder.box({ s * 0.5f, -brick::PlateHeight - 0.9f, s * 0.5f },
						{ s * 0.5f + 0.6f, 0.9f, s * 0.5f + 0.6f }, 0x2b2f36);
			for (int i = 1; i < 6; ++i) {
				const float t = static_cast<float>(i) * s / 6.0f;
				builder.box({ t, 0.005f, s * 0.5f }, { 0.012f, 0.005f, s * 0.5f }, 0xd2d0ca);
				builder.box({ s * 0.5f, 0.005f, t }, { s * 0.5f, 0.005f, 0.012f }, 0xd2d0ca);
			}
			return builder.build();
		}

		utility::graphic::Mesh baseMesh(void)
		{
			MeshBuilder builder;
			const float size = static_cast<float>(brick::BaseSize);
			builder.box(glm::vec3(size * 0.5f, -brick::PlateHeight * 0.5f,
								  size * 0.5f),
						glm::vec3(size * 0.5f, brick::PlateHeight * 0.5f,
								  size * 0.5f),
						BaseColor);
			for (int x = 0; x < brick::BaseSize; ++x) {
				for (int z = 0; z < brick::BaseSize; ++z) {
					builder.stud(glm::vec3(static_cast<float>(x) + 0.5f, 0.0f,
										   static_cast<float>(z) + 0.5f),
								 BaseColor);
				}
			}
			// A wooden table under the base plate.
			builder.box(glm::vec3(size * 0.5f, -brick::PlateHeight - 0.6f,
								  size * 0.5f),
						glm::vec3(size * 0.5f + 5.0f, 0.6f, size * 0.5f + 4.0f),
						0xb9804f);
			builder.box(glm::vec3(size * 0.5f, -brick::PlateHeight - 1.23f,
								  size * 0.5f),
						glm::vec3(size * 0.5f + 5.2f, 0.05f, size * 0.5f + 4.2f),
						0x7a4b2a);
			return builder.build();
		}

		/// Unlit backdrop: a vertical gradient from `top` to `bottom`.
		utility::graphic::Mesh skyMesh(float width, float height,
									   std::uint32_t top, std::uint32_t middle,
									   std::uint32_t bottom)
		{
			MeshBuilder builder;
			builder.flags  = glm::vec2(1.0f, 0.0f);
			const float hw = width * 0.5f;
			const float hh = height * 0.5f;
			builder.quad({ -hw, 0, 0 }, { hw, 0, 0 }, { hw, hh, 0 },
						 { -hw, hh, 0 }, { 0, 0, 1 }, shade(middle, 1.0f));
			auto &v = builder.vertices;
			v[v.size() - 2] = VertexF(utility::graphic::PositionF(hw, hh, 0),
									  utility::math::Vector<float, 3> { 0, 0, 1 },
									  utility::math::Vector<float, 2> { 1, 0 },
									  shade(top, 1.0f));
			v[v.size() - 1] = VertexF(utility::graphic::PositionF(-hw, hh, 0),
									  utility::math::Vector<float, 3> { 0, 0, 1 },
									  utility::math::Vector<float, 2> { 1, 0 },
									  shade(top, 1.0f));
			builder.quad({ -hw, -hh, 0 }, { hw, -hh, 0 }, { hw, 0, 0 },
						 { -hw, 0, 0 }, { 0, 0, 1 }, shade(middle, 1.0f));
			v[v.size() - 4] = VertexF(utility::graphic::PositionF(-hw, -hh, 0),
									  utility::math::Vector<float, 3> { 0, 0, 1 },
									  utility::math::Vector<float, 2> { 1, 0 },
									  shade(bottom, 1.0f));
			v[v.size() - 3] = VertexF(utility::graphic::PositionF(hw, -hh, 0),
									  utility::math::Vector<float, 3> { 0, 0, 1 },
									  utility::math::Vector<float, 2> { 1, 0 },
									  shade(bottom, 1.0f));
			return builder.build();
		}

		/// Ray against an axis-aligned box; returns the distance or -1.
		float rayBox(const glm::vec3 &origin, const glm::vec3 &direction,
					 const glm::vec3 &lo, const glm::vec3 &hi,
					 glm::vec3 &normal)
		{
			float tNear = -std::numeric_limits<float>::max();
			float tFar	= std::numeric_limits<float>::max();
			for (int axis = 0; axis < 3; ++axis) {
				if (std::abs(direction[axis]) < 1e-6f) {
					if (origin[axis] < lo[axis] || origin[axis] > hi[axis]) {
						return -1.0f;
					}
					continue;
				}
				float t0 = (lo[axis] - origin[axis]) / direction[axis];
				float t1 = (hi[axis] - origin[axis]) / direction[axis];
				float sign = -1.0f;
				if (t0 > t1) {
					std::swap(t0, t1);
					sign = 1.0f;
				}
				if (t0 > tNear) {
					tNear		 = t0;
					normal		 = glm::vec3(0);
					normal[axis] = sign;
				}
				tFar = std::min(tFar, t1);
				if (tNear > tFar || tFar < 0) {
					return -1.0f;
				}
			}
			return tNear >= 0 ? tNear : -1.0f;
		}

		std::string hex(std::uint32_t rgb)
		{
			char text[8];
			std::snprintf(text, sizeof(text), "%06x", rgb & 0xffffff);
			return text;
		}

		std::size_t partIndexOf(const std::string &id)
		{
			for (std::size_t i = 0; i < brick::Parts.size(); ++i) {
				if (brick::Parts[i].id == id) {
					return i;
				}
			}
			return 0;
		}

		bool samePlace(const brick::Brick &a, const brick::Brick &b)
		{
			return a.part == b.part && a.x == b.x && a.y == b.y && a.z == b.z
				&& brick::footprint(a) == brick::footprint(b)
				&& (a.color & 0xffffff) == (b.color & 0xffffff);
		}
	}	 // namespace

	Workshop::Workshop(evan::Engine &engine, scripting::BrickBridge &bridge,
					   std::shared_ptr<utility::RessourceProvider> resources)
		: _engine(engine)
		, _bridge(bridge)
	{
		_ghost.part = std::string(brick::Parts[_partIndex].id);
		// Same order as Sound. A missing file only silences that sound.
		for (const char *name:
			 { "snap", "pop", "thud", "rumble", "fanfare", "site-block",
			   "site-concrete", "site-wood", "site-glass", "site-steel",
			   "site-tile" }) {
			try {
				_sounds.push_back(resources->loadAudioSource(
					std::string("sounds/") + name + ".wav"));
			} catch (const std::exception &error) {
				std::cerr << "[brick] no sound " << name << ": " << error.what()
						  << std::endl;
				_sounds.push_back(nullptr);
			}
		}
	}

	Workshop::Sound Workshop::materialSound(const brick::Brick &b)
	{
		const brick::Part *part = brick::findPart(b.part);
		const std::uint32_t rgb = b.color & 0xffffff;
		if (part != nullptr && part->shape == brick::Shape::Slope) {
			return Sound::Tile;
		}
		switch (rgb) {
			case 0x7fb2ff:
				return Sound::Glass;
			case 0xf6b800:
				return Sound::Steel;
			case 0x8d5a2b:
				return Sound::Wood;
			case 0x9e9e9e:
				return Sound::Concrete;
			default:
				return Sound::Block;
		}
	}

	void Workshop::play(Sound sound, float pitch)
	{
		// Site mode: the brick snap becomes the sound of the material laid.
		if (_site && sound == Sound::Snap) {
			sound = _siteSound;
			pitch = 0.9f + (pitch - 0.9f) * 0.5f;
		}
		const auto index = static_cast<std::size_t>(sound);
		if (index < _sounds.size() && _sounds[index]) {
			_sounds[index]->stop();
			_sounds[index]->setPitch(pitch);
			_sounds[index]->play();
		}
	}

	Workshop::~Workshop(void) = default;

	void Workshop::placeBoard(void)
	{
		const auto view		= _engine.getView();
		const auto position = view.getPose().getPosition();
		const auto forward	= view.getForward();
		const glm::vec3 eye(position.x, position.y, position.z);
		glm::vec3 ahead(forward.x, 0.0f, forward.z);
		if (glm::length(ahead) < 1e-3f) {
			ahead = glm::vec3(0, 0, -1);
		}
		ahead = glm::normalize(ahead);

		const float farPlane  = view.getFarPlane();
		const float nearPlane = view.getNearPlane();
		const float distance =
			std::clamp(farPlane * 0.3f, nearPlane * 40.0f, farPlane * 0.6f);
		const float tanHalf = std::tan(std::abs(view.getFieldOfView().getRight()));
		// The board takes about two thirds of the width of the view.
		const float scale = 0.42f * 2.0f * distance * tanHalf
			/ static_cast<float>(brick::BaseSize);

		const float yaw = std::atan2(-ahead.x, -ahead.z);
		const float half = static_cast<float>(brick::BaseSize) * 0.5f;
		// guillaume's panel sits on the right: keep the board on the left.
		const glm::vec3 right = glm::cross(ahead, glm::vec3(0, 1, 0));

		_boardOrigin = eye + ahead * distance - right * (distance * 0.32f)
			- glm::vec3(0, distance * 0.08f, 0);
		_boardYaw	 = yaw;
		_boardScale	 = scale;
		(void)half;
		setZoom(1.0f);
		_boardPlaced = true;

		std::cout << "[brick] board at distance " << distance << ", scale "
				  << scale << " (near " << nearPlane << ", far " << farPlane
				  << ")" << std::endl;

		_baseObject	   = _engine.addMesh(baseMesh(), "default_material", "mesh");
		_terrainObject = _engine.addMesh(terrainMesh(), "default_material", "mesh");
		_engine.setObjectTransform(_baseObject, _board);

		// A sunset backdrop far behind the board, facing the camera.
		const float skyDistance = std::min(farPlane * 0.85f, distance * 2.8f);
		_skyWidth = 2.6f * skyDistance * tanHalf;
		_skyPose  = glm::translate(glm::mat4(1.0f), eye + ahead * skyDistance);
		_skyPose  = glm::rotate(_skyPose, yaw, glm::vec3(0, 1, 0));
		setSky(false);
	}

	void Workshop::setSky(bool night)
	{
		_night = night;
		removeObject(_skyObject);
		_skyObject = _site
			// Site mode: a neutral studio backdrop, like a model on display.
			? _engine.addMesh(
				  skyMesh(_skyWidth, _skyWidth, 0xc9ced6, 0xf2f3f5, 0xdcdfe4),
				  "default_material", "mesh")
			: night
			? _engine.addMesh(
				  skyMesh(_skyWidth, _skyWidth, 0x060a1e, 0x23295a, 0x6b3f78),
				  "default_material", "mesh")
			: _engine.addMesh(
				  skyMesh(_skyWidth, _skyWidth, 0x2b4c8c, 0x8fb8e8, 0xf6c89a),
				  "default_material", "mesh");
		_engine.setObjectTransform(_skyObject, _skyPose);
	}

	void Workshop::playScriptedKeys(float deltaSeconds)
	{
		const char *script = std::getenv("BRICK_KEYS");
		if (script == nullptr) {
			return;
		}
		_scriptTime += deltaSeconds;
		std::istringstream steps(script);
		std::string step;
		for (std::size_t index = 0; std::getline(steps, step, ','); ++index) {
			float at	= 0.0f;
			char letter = 0;
			if (index < _scriptNext
				|| std::sscanf(step.c_str(), "%f:%c", &at, &letter) != 2
				|| _scriptTime < at) {
				continue;
			}
			_scriptNext = index + 1;
			std::cout << "[brick] key " << letter << " at " << _scriptTime
					  << " s" << std::endl;
			// "#" stands for F3, the site report.
			press(letter == '#'
					  ? static_cast<std::int32_t>(
						  utility::event::KeyboardEvent::KeyCode::F3)
					  : static_cast<std::int32_t>(std::toupper(
						  static_cast<unsigned char>(letter))));
		}
	}

	void Workshop::setZoom(float zoom)
	{
		_zoom			 = std::clamp(zoom, 0.25f, 1.6f);
		const float half = static_cast<float>(brick::BaseSize) * 0.5f;
		// Zoomed out for a tall build: look at it more from the side, so it
		// rises in front of the camera instead of towards it.
		const float tilt = 66.0f - 26.0f * std::clamp(1.0f - _zoom, 0.0f, 1.0f);
		_boardBase		 = glm::translate(glm::mat4(1.0f), _boardOrigin);
		_boardBase = glm::rotate(_boardBase, _boardYaw, glm::vec3(0, 1, 0));
		_boardBase = glm::rotate(_boardBase, glm::radians(tilt), glm::vec3(1, 0, 0));
		_boardBase = glm::scale(_boardBase, glm::vec3(_boardScale * _zoom));
		_boardBase = glm::translate(_boardBase, glm::vec3(-half, 0, -half));
		setBoardAngle(_spin);
	}

	void Workshop::fitToBuild(void)
	{
		int top = 0;
		for (const Placed &placed: _placed) {
			top = std::max(top, placed.brick.y + brick::heightOf(placed.brick));
		}
		for (const auto *list: { &_guide, &_queue, &_plan }) {
			for (const brick::Brick &b: *list) {
				top = std::max(top, b.y + brick::heightOf(b));
			}
		}
		const float height = static_cast<float>(top) * brick::PlateHeight;
		setZoom(std::min(1.0f, 24.0f / (height * 2.8f + 10.0f)) + 0.02f);
	}

	void Workshop::setBoardAngle(float angle)
	{
		_spin			 = angle;
		const float half = static_cast<float>(brick::BaseSize) * 0.5f;
		_board = glm::translate(_boardBase, glm::vec3(half, 0, half));
		_board = glm::rotate(_board, angle, glm::vec3(0, 1, 0));
		_board = glm::translate(_board, glm::vec3(-half, 0, -half));
		const glm::mat4 hidden = glm::scale(glm::mat4(1.0f), glm::vec3(0.0f));
		_engine.setObjectTransform(_baseObject, _site ? hidden : _board);
		if (_terrainObject != 0) {
			_engine.setObjectTransform(_terrainObject, _site ? _board : hidden);
		}
		if (_floorPlan != 0) {
			_engine.setObjectTransform(_floorPlan, _board);
		}
		if (!_physics.running()) {
			for (const Placed &placed: _placed) {
				if (placed.age >= DropTime) {
					_engine.setObjectTransform(
						placed.object, _board * brick::restTransform(placed.brick));
				}
			}
		}
	}

	void Workshop::eyedropper(void)
	{
		glm::vec3 point;
		glm::vec3 normal;
		int hit = -2;
		if (!pick(point, normal, hit) || hit < 0) {
			return;
		}
		const brick::Brick &b = _placed[static_cast<std::size_t>(hit)].brick;
		_partIndex			  = partIndexOf(b.part);
		_rotation			  = b.rot;
		for (std::size_t i = 0; i < Palette.size(); ++i) {
			if (Palette[i].rgb == (b.color & 0xffffff)) {
				_colorIndex = i;
			}
		}
		_message	 = "Pipette : " + b.part;
		_messageTime = 2.0f;
		play(Sound::Pop, 1.4f);
	}

	void Workshop::paint(void)
	{
		glm::vec3 point;
		glm::vec3 normal;
		int hit = -2;
		if (_physics.running() || !pick(point, normal, hit) || hit < 0) {
			return;
		}
		Placed &placed = _placed[static_cast<std::size_t>(hit)];
		if (placed.brick.color == Palette[_colorIndex].rgb) {
			return;
		}
		placed.brick.color = Palette[_colorIndex].rgb;
		removeObject(placed.object);
		placed.object = addObject(placed.brick, false);
		puff(placed.brick, 6, false);
		play(Sound::Snap, 1.35f);
	}

	void Workshop::explode(void)
	{
		glm::vec3 point;
		glm::vec3 normal;
		int hit = -2;
		if (!pick(point, normal, hit)) {
			return;
		}
		setPhysics(true);
		constexpr float Radius = 7.0f;
		for (std::size_t i = 0; i < _placed.size(); ++i) {
			const glm::vec3 centre = glm::vec3(_physics.transform(i)[3]);
			glm::vec3 away		   = centre - point;
			const float distance   = glm::length(away);
			if (distance > Radius) {
				continue;
			}
			away = distance > 1e-3f ? away / distance : glm::vec3(0, 1, 0);
			_physics.push(i, glm::normalize(away + glm::vec3(0, 0.8f, 0)),
						  160.0f * (1.0f - distance / Radius) + 40.0f);
		}
		brick::Brick at;
		at.x	 = static_cast<int>(point.x);
		at.z	 = static_cast<int>(point.z);
		at.y	 = static_cast<int>(point.y / brick::PlateHeight);
		at.color = 0xffb347;
		puff(at, 24, false);
		play(Sound::Thud, 0.55f);
		play(Sound::Rumble, 1.6f);
		_message	 = "BOUM !";
		_messageTime = 2.0f;
	}

	void Workshop::inspire(void)
	{
		clear();
		static unsigned seed = 7;
		seed				 = seed * 1103515245u + 12345u;
		auto random			 = [](int range) {
			 seed = seed * 1103515245u + 12345u;
			 return static_cast<int>((seed >> 16) % static_cast<unsigned>(range));
		};
		// Two different colours for the walls and the roof.
		const auto wallIndex = static_cast<std::size_t>(random(6));
		const auto roofIndex =
			(wallIndex + 1 + static_cast<std::size_t>(random(5))) % Palette.size();
		const std::uint32_t wall = Palette[wallIndex].rgb;
		const std::uint32_t roof = Palette[roofIndex].rgb;
		std::vector<brick::Brick> bricks;
		auto add = [&bricks](const char *part, int x, int y, int z, int rot,
							 std::uint32_t color) {
			brick::Brick b;
			b.part	= part;
			b.x		= x;
			b.y		= y;
			b.z		= z;
			b.rot	= rot;
			b.color = color;
			bricks.push_back(b);
		};
		switch (random(3)) {
			case 0: {	 // A little house with a sloped roof.
				const int x0 = 6 + random(6);
				const int z0 = 6 + random(6);
				add("tile2x2", x0 + 3, 0, z0 - 2, 0, 0x8a8a8a);
				for (int layer = 0; layer < 3; ++layer) {
					const int y	   = layer * 3;
					const int skip = layer % 2 == 0 ? 0 : 2;
					for (int i = 0; i < 2; ++i) {
						add("2x4", x0 + skip + i * 4 - (skip ? 2 : 0), y, z0, 90,
							wall);
						add("2x4", x0 + skip + i * 4 - (skip ? 2 : 0), y, z0 + 6,
							90, wall);
					}
					add("2x4", x0, y, z0 + 2, 0, wall);
					add("2x4", x0 + 6, y, z0 + 2, 0, wall);
				}
				for (int i = 0; i < 4; ++i) {
					add("slope2x2", x0 + i * 2, 9, z0, 180, roof);
					add("slope2x2", x0 + i * 2, 9, z0 + 6, 0, roof);
					add("2x4", x0 + i * 2, 9, z0 + 2, 0, roof);
				}
				add("round1x1", x0 + 1, 12, z0 + 3, 0, 0xf4f4f4);
				break;
			}
			case 1: {	 // A striped tower with a round top.
				const int x0 = 9 + random(4);
				const int z0 = 9 + random(4);
				for (int layer = 0; layer < 7; ++layer) {
					add("2x2", x0, layer * 3, z0, 0,
						layer % 2 == 0 ? wall : 0xf4f4f4);
					add("2x2", x0 + 2, layer * 3, z0, 0,
						layer % 2 == 0 ? 0xf4f4f4 : wall);
				}
				add("round1x1", x0 + 1, 21, z0, 0, roof);
				add("round1x1", x0 + 2, 21, z0 + 1, 0, roof);
				break;
			}
			default: {	  // A stepped pyramid.
				const int c = 12;
				for (int level = 0; level < 5; ++level) {
					const int r = 5 - level;
					for (int x = c - r; x < c + r; x += 2) {
						for (int z = c - r; z < c + r; z += 2) {
							add("2x2", x, level * 3, z, 0,
								level % 2 == 0 ? wall : roof);
						}
					}
				}
				add("round1x1", c, 15, c, 0, 0xf2cd37);
				break;
			}
		}
		_queue	   = bricks;
		_queueTime = 0.0f;
		_message   = "Inspiration : " + std::to_string(bricks.size()) + " briques";
		_messageTime = 3.0f;
		fitToBuild();
	}

	std::size_t Workshop::addObject(const brick::Brick &brick, bool ghost)
	{
		const brick::Part *part = brick::findPart(brick.part);
		if (part == nullptr) {
			return 0;
		}
		const std::uint32_t rgb = ghost ? mix(brick.color, 0xffffff, 0.35f)
										: brick.color;
		const glm::vec2 flags(0.0f, ghost ? 1.0f : 0.0f);
		const float grow = ghost ? 1.03f : 1.0f;
		// Site mode draws building materials, the brick mode bricks.
		const std::size_t object = _engine.addMesh(
			_site ? materialMesh(*part, brick.color & 0xffffff, grow, flags)
				  : partMesh(*part, rgb, grow, flags),
			"default_material", "mesh");
		_engine.setObjectTransform(object, _board * brick::restTransform(brick));
		return object;
	}

	void Workshop::removeObject(std::size_t object)
	{
		if (object != 0) {
			_engine.removeObject(nullptr, object);
		}
	}

	bool Workshop::pick(glm::vec3 &point, glm::vec3 &normal,
						int &hitIndex) const
	{
		if (_mouse.x < 0) {
			return false;
		}
		glm::vec3 origin;
		glm::vec3 direction;
		try {
			const auto ray = _engine.getView().viewPointToRay(
				utility::math::Vector<float, 2> { _mouse.x, _mouse.y });
			const auto o = ray.getOrigin();
			const auto d = ray.getDirection();
			origin		 = glm::vec3(o.x, o.y, o.z);
			direction	 = glm::vec3(d.x, d.y, d.z);
		} catch (const std::exception &) {
			return false;
		}
		const glm::mat4 toBoard = glm::inverse(_board);
		const glm::vec3 boardOrigin = glm::vec3(toBoard * glm::vec4(origin, 1));
		const glm::vec3 boardDirection =
			glm::normalize(glm::vec3(toBoard * glm::vec4(direction, 0)));

		float best = std::numeric_limits<float>::max();
		hitIndex   = -2;

		// The base plate.
		glm::vec3 faceNormal;
		const float base = static_cast<float>(brick::BaseSize);
		float t = rayBox(boardOrigin, boardDirection,
						 glm::vec3(0, -brick::PlateHeight, 0),
						 glm::vec3(base, 0, base), faceNormal);
		if (t >= 0 && t < best) {
			best	 = t;
			normal	 = faceNormal;
			hitIndex = -1;
		}
		// Each brick, as a box in its own frame (it may have moved).
		for (std::size_t i = 0; i < _placed.size(); ++i) {
			const brick::Brick &b	= _placed[i].brick;
			const brick::Part *part = brick::findPart(b.part);
			if (part == nullptr) {
				continue;
			}
			const glm::mat4 local = _physics.running()
				? _physics.transform(i)
				: brick::restTransform(b);
			const glm::mat4 toLocal = glm::inverse(local);
			const glm::vec3 o = glm::vec3(toLocal * glm::vec4(boardOrigin, 1));
			const glm::vec3 d = glm::vec3(toLocal * glm::vec4(boardDirection, 0));
			const glm::vec3 half(static_cast<float>(part->width) * 0.5f,
								 static_cast<float>(part->height)
									 * brick::PlateHeight * 0.5f,
								 static_cast<float>(part->depth) * 0.5f);
			t = rayBox(o, d, -half, half, faceNormal);
			if (t >= 0 && t < best) {
				best	 = t;
				normal	 = glm::normalize(
					 glm::vec3(local * glm::vec4(faceNormal, 0)));
				hitIndex = static_cast<int>(i);
			}
		}
		if (hitIndex == -2) {
			return false;
		}
		point = boardOrigin + boardDirection * best;
		return true;
	}

	int Workshop::stackHeight(int x, int z, int width, int depth) const
	{
		int top = 0;
		for (const Placed &placed: _placed) {
			const brick::Brick &b = placed.brick;
			const auto [w, d]	  = brick::footprint(b);
			if (b.x < x + width && x < b.x + w && b.z < z + depth
				&& z < b.z + d) {
				top = std::max(top, b.y + brick::heightOf(b));
			}
		}
		return top;
	}

	void Workshop::updateGhost(void)
	{
		_ghost.part	 = std::string(brick::Parts[_partIndex].id);
		_ghost.color = Palette[_colorIndex].rgb;
		_ghost.rot	 = _rotation;
		_ghost.loose = _looseMode;
		_ghost.offset =
			_looseMode ? glm::vec3(0.5f, 0.0f, 0.35f) : glm::vec3(0.0f);

		glm::vec3 point;
		glm::vec3 normal;
		int hit		= -2;
		_ghostValid = !_physics.running() && pick(point, normal, hit);
		if (_ghostValid) {
			const glm::vec3 anchor =
				normal.y > 0.5f ? point : point + normal * 0.5f;
			const auto [width, depth] = brick::footprint(_ghost);
			_ghost.x = std::clamp(
				static_cast<int>(std::lround(anchor.x - width * 0.5f)), 0,
				brick::BaseSize - width);
			_ghost.z = std::clamp(
				static_cast<int>(std::lround(anchor.z - depth * 0.5f)), 0,
				brick::BaseSize - depth);
			_ghost.y = stackHeight(_ghost.x, _ghost.z, width, depth);
			_ghostValid = _ghost.y + brick::heightOf(_ghost) <= MaxHeight;
		}

		const std::string key = _ghost.part + hex(_ghost.color);
		if (key != _ghostKey) {
			removeObject(_ghostObject);
			_ghostObject = addObject(_ghost, true);
			_ghostKey	 = key;
		}
		const glm::mat4 hidden = glm::scale(glm::mat4(1.0f), glm::vec3(0.0f));
		_engine.setObjectTransform(
			_ghostObject,
			_ghostValid ? _board * brick::restTransform(_ghost) : hidden);
	}

	void Workshop::place(void)
	{
		if (!_ghostValid || _physics.running()) {
			return;
		}
		if (!_guide.empty() && _guideStep < _guide.size()) {
			if (!samePlace(_ghost, _guide[_guideStep])) {
				_message =
					"Pas tout a fait : pose la brique a l'endroit qui clignote";
				_messageTime = 3.0f;
				return;
			}
		}
		_siteSound	  = materialSound(_ghost);
		Placed placed { _ghost, 0 };
		placed.object = addObject(placed.brick, false);
		placed.age	  = 0.0f;
		_placed.push_back(placed);
		puff(placed.brick, 8, false);
		play(Sound::Snap,
			 0.92f + 0.04f * static_cast<float>(_placed.size() % 5));

		// Symmetry: the mirror image across the middle of the board.
		if (_mirror && _guide.empty()) {
			brick::Brick twin		  = _ghost;
			const auto [width, depth] = brick::footprint(twin);
			twin.x					  = brick::BaseSize - twin.x - width;
			if (twin.rot == 90 || twin.rot == 270) {
				twin.rot = (twin.rot + 180) % 360;
			}
			if (twin.x != _ghost.x) {
				twin.y = stackHeight(twin.x, twin.z, width, depth);
				Placed mirrored { twin, 0, 0.0f };
				mirrored.object = addObject(twin, false);
				_placed.push_back(mirrored);
				puff(twin, 6, false);
			}
		}

		if (!_guide.empty() && _guideStep < _guide.size()) {
			if (!_chronoRunning && _guideStep == 0) {
				_chronoRunning = true;
				_chrono		   = 0.0f;
			}
			++_guideStep;
			_message	 = _guideStep == _guide.size()
					 ? "Bravo, construction terminee !"
					 : "Bien joue, brique suivante";
			_messageTime = 3.0f;
			if (_guideStep == _guide.size()) {
				_chronoRunning = false;
				char text[64];
				std::snprintf(text, sizeof(text),
							  "Bravo ! Termine en %.1f s, score envoye", _chrono);
				_message		 = text;
				_messageTime	 = 8.0f;
				_bridge.request	 = "score";
				_bridge.argument = std::to_string(_chrono);
				celebrate();
			}
		}
	}

	void Workshop::puff(const brick::Brick &from, int count, bool confetti)
	{
		if (_site) {
			return;	   // a professional model: no dust, no confetti
		}
		const glm::vec3 centre = brick::centreOf(from)
			- glm::vec3(0, brick::sizeOf(from).y * 0.5f, 0);
		for (int i = 0; i < count; ++i) {
			Particle *slot = nullptr;
			for (Particle &particle: _particles) {
				if (particle.life <= 0.0f) {
					slot = &particle;
					break;
				}
			}
			if (slot == nullptr) {
				if (_particles.size() >= 96) {
					return;
				}
				_particles.push_back({});
				slot = &_particles.back();
			}
			const std::uint32_t rgb = confetti
				? Palette[static_cast<std::size_t>(i) % Palette.size()].rgb
				: mix(from.color, 0xffffff, 0.7f);
			if (slot->object == 0 || slot->color != rgb) {
				removeObject(slot->object);
				MeshBuilder builder;
				builder.box(glm::vec3(0), glm::vec3(0.5f, 0.2f, 0.5f), rgb);
				slot->object = _engine.addMesh(builder.build(),
											   "default_material", "mesh");
				slot->color = rgb;
			}
			const float angle = static_cast<float>(i) * 2.399963f
				+ static_cast<float>(_placed.size());
			const float speed = confetti ? 9.0f : 4.0f;
			slot->position	  = confetti ? glm::vec3(12.0f, 1.0f, 12.0f)
										 : centre;
			slot->velocity	  = glm::vec3(std::cos(angle) * speed,
										  confetti ? 14.0f + static_cast<float>(i % 5)
												   : 2.5f,
										  std::sin(angle) * speed);
			slot->spin		  = angle;
			slot->size		  = confetti ? 0.45f : 0.22f;
			slot->life		  = confetti ? 2.2f : 0.45f;
		}
	}

	void Workshop::celebrate(void)
	{
		brick::Brick centre;
		centre.x = 12;
		centre.z = 12;
		puff(centre, 60, true);
		play(Sound::Fanfare);
	}

	void Workshop::animate(float deltaSeconds)
	{
		// Freshly placed bricks drop in and squash on landing.
		if (!_physics.running()) {
			for (Placed &placed: _placed) {
				if (placed.age >= DropTime) {
					continue;
				}
				placed.age = std::min(DropTime, placed.age + deltaSeconds);
				const float t		= placed.age / DropTime;
				const float fall	= (1.0f - t) * (1.0f - t) * 2.5f;
				const float squash	= t > 0.7f
					 ? 1.0f - std::sin((t - 0.7f) / 0.3f * 3.14159f) * 0.18f
					 : 1.0f;
				glm::mat4 pose = brick::restTransform(placed.brick);
				pose = glm::translate(pose, glm::vec3(0, fall, 0));
				pose = glm::scale(pose, glm::vec3(1.0f + (1.0f - squash) * 0.5f,
												  squash,
												  1.0f + (1.0f - squash) * 0.5f));
				_engine.setObjectTransform(placed.object, _board * pose);
			}
		}
		// Dust and confetti.
		const glm::mat4 hidden = glm::scale(glm::mat4(1.0f), glm::vec3(0.0f));
		for (Particle &particle: _particles) {
			if (particle.life <= 0.0f) {
				continue;
			}
			particle.life -= deltaSeconds;
			particle.velocity.y -= 25.0f * deltaSeconds;
			particle.position += particle.velocity * deltaSeconds;
			particle.spin += deltaSeconds * 6.0f;
			if (particle.life <= 0.0f) {
				_engine.setObjectTransform(particle.object, hidden);
				continue;
			}
			glm::mat4 pose = glm::translate(glm::mat4(1.0f), particle.position);
			pose = glm::rotate(pose, particle.spin, glm::vec3(0.3f, 1.0f, 0.5f));
			pose = glm::scale(pose,
							  glm::vec3(particle.size
										* std::min(1.0f, particle.life * 3.0f)));
			_engine.setObjectTransform(particle.object, _board * pose);
		}
	}

	void Workshop::removeUnderCursor(void)
	{
		glm::vec3 point;
		glm::vec3 normal;
		int hit = -2;
		if (_physics.running() || !pick(point, normal, hit) || hit < 0) {
			return;
		}
		play(Sound::Pop);
		removeObject(_placed[static_cast<std::size_t>(hit)].object);
		_placed.erase(_placed.begin() + hit);
	}

	void Workshop::undo(void)
	{
		if (_physics.running() || _placed.empty()) {
			return;
		}
		play(Sound::Pop);
		removeObject(_placed.back().object);
		_placed.pop_back();
		if (!_guide.empty() && _guideStep > 0) {
			--_guideStep;
		}
	}

	void Workshop::clear(void)
	{
		setPhysics(false);
		_queue.clear();
		for (const Placed &placed: _placed) {
			removeObject(placed.object);
		}
		_placed.clear();
		_guide.clear();
		_guideStep = 0;
		for (const std::size_t object: _planObjects) {
			removeObject(object);
		}
		_planObjects.clear();
		_plan.clear();
		_planBuilt.clear();
		_site		 = false;
		_defects	 = 0;
		_quakeBroken = 0;
		_quakeDone	 = false;
		for (const Reserve &reserve: _reserves) {
			removeObject(reserve.object);
		}
		_reserves.clear();
		_events.clear();
		_phaseNames.clear();
		_planPhase.clear();
		_phaseDone.clear();
		_unsupported = 0;
		_siteDemo	 = false;
		removeObject(_floorPlan);
		_floorPlan = 0;
		if (_boardPlaced) {
			setBoardAngle(_spin);
			setSky(_night);
		}
	}

	namespace
	{
		/// Work package of a plan brick: roof for slopes and anything above
		/// the walls, foundations on the base, then one per floor (three
		/// brick heights).
		int phaseKey(const brick::Brick &b, int roofFrom)
		{
			const brick::Part *part = brick::findPart(b.part);
			if ((part != nullptr && part->shape == brick::Shape::Slope)
				|| b.y >= roofFrom) {
				return 1000;
			}
			if (b.y < 3) {
				return 0;
			}
			return 1 + (b.y - 3) / 9;
		}

		/// Which bricks have a chain of studs down to the base plate.
		std::vector<bool> supported(const std::vector<brick::Brick> &bricks)
		{
			std::vector<bool> held(bricks.size(), false);
			std::vector<std::size_t> todo;
			for (std::size_t i = 0; i < bricks.size(); ++i) {
				if (bricks[i].y == 0 && !bricks[i].loose) {
					held[i] = true;
					todo.push_back(i);
				}
			}
			while (!todo.empty()) {
				const brick::Brick &a = bricks[todo.back()];
				todo.pop_back();
				const auto [aw, ad] = brick::footprint(a);
				for (std::size_t j = 0; j < bricks.size(); ++j) {
					const brick::Brick &b = bricks[j];
					if (held[j] || b.loose) {
						continue;
					}
					const auto [bw, bd] = brick::footprint(b);
					const bool touching = b.y == a.y + brick::heightOf(a)
						|| a.y == b.y + brick::heightOf(b);
					if (touching && a.x < b.x + bw && b.x < a.x + aw
						&& a.z < b.z + bd && b.z < a.z + ad) {
						held[j] = true;
						todo.push_back(j);
					}
				}
			}
			return held;
		}

		std::string phaseName(int key)
		{
			if (key == 1000) {
				return "Toiture";
			}
			if (key == 0) {
				return "Fondations";
			}
			return key == 1 ? "Murs RDC" : "Niveau " + std::to_string(key - 1);
		}

		/// Colours of the work packages in the "par lot" view.
		constexpr std::array<std::uint32_t, 6> PhaseColors { 0x8d6e63, 0x42a5f5,
															  0x66bb6a, 0xab47bc,
															  0x26c6da, 0xef5350 };

		std::string escapeJson(const std::string &text)
		{
			std::string out;
			for (const char c: text) {
				if (c == '"' || c == '\\') {
					out += '\\';
					out += c;
				} else if (static_cast<unsigned char>(c) < 0x20) {
					out += ' ';
				} else {
					out += c;
				}
			}
			return out;
		}

		std::string brickJson(const brick::Brick &b, const char *status)
		{
			std::ostringstream out;
			out << "{\"part\":\"" << b.part << "\",\"x\":" << b.x << ",\"y\":"
				<< b.y << ",\"z\":" << b.z << ",\"rot\":" << b.rot
				<< ",\"color\":\"#" << hex(b.color) << "\""
				<< (b.loose ? ",\"loose\":true" : "") << ",\"status\":\""
				<< status << "\"}";
			return out.str();
		}

		utility::graphic::Mesh pinMesh(int id)
		{
			MeshBuilder builder;
			builder.flags = glm::vec2(0.0f, 1.0f);
			builder.cylinder(glm::vec3(0), 0.07f, 2.6f, 0x37474f, 6);
			// The flag, its colour cycling so neighbours stay apart.
			const std::uint32_t flag = id % 2 == 0 ? 0xff9800 : 0xffc107;
			builder.box(glm::vec3(0.45f, 2.3f, 0.0f), glm::vec3(0.45f, 0.28f, 0.04f),
						flag);
			builder.box(glm::vec3(0, 0.05f, 0), glm::vec3(0.22f, 0.05f, 0.22f),
						0x37474f);
			return builder.build();
		}

		/// A tower crane: the mast, then the jib that turns on top of it.
		utility::graphic::Mesh craneMastMesh(void)
		{
			MeshBuilder builder;
			const std::uint32_t yellow = 0xf6b800;
			builder.box(glm::vec3(0, 0.4f, 0), glm::vec3(1.2f, 0.4f, 1.2f), 0x5d5d5d);
			for (int i = 0; i < 12; ++i) {
				const float y = 0.8f + static_cast<float>(i) * 1.1f;
				builder.box(glm::vec3(0, y + 0.5f, 0), glm::vec3(0.38f, 0.5f, 0.38f),
							i % 2 == 0 ? yellow : 0xe0a800);
			}
			builder.box(glm::vec3(0, 14.3f, 0), glm::vec3(0.6f, 0.5f, 0.6f), 0x37474f);
			return builder.build();
		}

		utility::graphic::Mesh craneJibMesh(void)
		{
			MeshBuilder builder;
			const std::uint32_t yellow = 0xf6b800;
			builder.box(glm::vec3(5.5f, 0, 0), glm::vec3(7.5f, 0.25f, 0.3f), yellow);
			builder.box(glm::vec3(-3.8f, -0.5f, 0), glm::vec3(1.0f, 0.6f, 0.6f),
						0x5d5d5d);
			builder.box(glm::vec3(0, 1.3f, 0), glm::vec3(0.2f, 1.3f, 0.2f), yellow);
			builder.box(glm::vec3(10.0f, -3.0f, 0), glm::vec3(0.03f, 3.0f, 0.03f),
						0x222222);
			builder.box(glm::vec3(10.0f, -6.2f, 0), glm::vec3(0.35f, 0.25f, 0.35f),
						0xd32f2f);
			return builder.build();
		}
	}	 // namespace

	namespace
	{
		utility::graphic::Mesh floorPlanMesh(const std::vector<brick::Brick> &plan)
		{
			MeshBuilder builder;
			builder.flags = glm::vec2(1.0f, 0.0f);	  // drawn ink, unlit
			int wallLevel = 1 << 30;
			for (const brick::Brick &b: plan) {
				if (b.y > 0) {
					wallLevel = std::min(wallLevel, b.y);
				}
			}
			const float y	  = 0.02f;
			const float thick = 0.035f;
			for (const brick::Brick &b: plan) {
				if (b.y != wallLevel && b.y != 0) {
					continue;
				}
				const auto [w, d]			= brick::footprint(b);
				const float x0				= static_cast<float>(b.x);
				const float z0				= static_cast<float>(b.z);
				const float x1				= x0 + static_cast<float>(w);
				const float z1				= z0 + static_cast<float>(d);
				const std::uint32_t ink		= b.y == 0 ? 0x9aa3ad : 0x1d2430;
				builder.box({ (x0 + x1) * 0.5f, y, z0 }, { (x1 - x0) * 0.5f, 0.004f, thick }, ink);
				builder.box({ (x0 + x1) * 0.5f, y, z1 }, { (x1 - x0) * 0.5f, 0.004f, thick }, ink);
				builder.box({ x0, y, (z0 + z1) * 0.5f }, { thick, 0.004f, (z1 - z0) * 0.5f }, ink);
				builder.box({ x1, y, (z0 + z1) * 0.5f }, { thick, 0.004f, (z1 - z0) * 0.5f }, ink);
			}
			return builder.build();
		}
	}	 // namespace

	void Workshop::logEvent(const std::string &text)
	{
		_events.push_back({ _siteTime, text });
		if (_events.size() > 300) {
			_events.erase(_events.begin());
		}
	}

	void Workshop::startSite(const std::vector<brick::Brick> &plan)
	{
		clear();
		_site	   = true;
		_showPlan  = true;
		_plan	   = plan;
		_planBuilt = std::vector<bool>(plan.size(), false);
		_siteTime  = 0.0f;
		_events.clear();
		_colorMode = 0;
		_cut	   = MaxHeight;

		// Work packages. The roof starts at the first slope, if any.
		int roofFrom = MaxHeight + 1;
		for (const brick::Brick &b: plan) {
			const brick::Part *part = brick::findPart(b.part);
			if (part != nullptr && part->shape == brick::Shape::Slope) {
				roofFrom = std::min(roofFrom, b.y);
			}
		}
		std::vector<int> keys;
		for (const brick::Brick &b: plan) {
			keys.push_back(phaseKey(b, roofFrom));
		}
		std::vector<int> sorted = keys;
		std::sort(sorted.begin(), sorted.end());
		sorted.erase(std::unique(sorted.begin(), sorted.end()), sorted.end());
		_phaseNames.clear();
		for (const int key: sorted) {
			_phaseNames.push_back(phaseName(key));
		}
		_planPhase.clear();
		for (const int key: keys) {
			_planPhase.push_back(static_cast<std::size_t>(
				std::lower_bound(sorted.begin(), sorted.end(), key)
				- sorted.begin()));
		}
		_phaseDone	  = std::vector<bool>(_phaseNames.size(), false);
		_planHeld	  = supported(plan);
		_currentPhase = 0;

		for (const brick::Brick &b: plan) {
			brick::Brick blueprint = b;
			blueprint.color		   = 0x2f6fd6;
			_planObjects.push_back(addObject(blueprint, true));
		}
		setSky(false);
		_floorPlan = _engine.addMesh(floorPlanMesh(plan), "default_material", "mesh");
		setBoardAngle(_spin);
		logEvent("Ouverture du chantier : " + std::to_string(plan.size())
				 + " briques au plan, " + std::to_string(_phaseNames.size())
				 + " lots");
		_message	 = "Chantier ouvert : suis le plan bleu, lot par lot";
		_messageTime = 5.0f;
		fitToBuild();
	}

	void Workshop::addReserve(void)
	{
		glm::vec3 point;
		glm::vec3 normal;
		int hit = -2;
		if (!_site || !pick(point, normal, hit)) {
			return;
		}
		Reserve reserve;
		reserve.id	   = static_cast<int>(_reserves.size()) + 1;
		reserve.point  = point;
		reserve.object = _engine.addMesh(pinMesh(reserve.id), "default_material",
										 "mesh");
		const char *notes[] = { "Joint a reprendre", "Aplomb a verifier",
								"Element a nettoyer", "Finition a revoir",
								"Controle du conducteur de travaux" };
		reserve.note = notes[static_cast<std::size_t>(reserve.id - 1) % 5];
		_reserves.push_back(reserve);
		logEvent("Reserve n" + std::to_string(reserve.id) + " : " + reserve.note);
		_message	 = "Reserve n" + std::to_string(reserve.id) + " posee";
		_messageTime = 2.5f;
		play(Sound::Pop, 0.8f);
	}

	void Workshop::evaluateSite(void)
	{
		// Which plan bricks are built, which placed bricks are defects.
		std::fill(_planBuilt.begin(), _planBuilt.end(), false);
		_defects = 0;
		std::vector<std::size_t> match(_placed.size(), _plan.size());
		for (std::size_t p = 0; p < _placed.size(); ++p) {
			Placed &placed = _placed[p];
			for (std::size_t i = 0; i < _plan.size(); ++i) {
				if (!_planBuilt[i] && samePlace(placed.brick, _plan[i])
					&& placed.brick.loose == _plan[i].loose) {
					_planBuilt[i] = true;
					match[p]	  = i;
					break;
				}
			}
			placed.defect = match[p] == _plan.size();
			if (placed.defect) {
				++_defects;
			}
		}

		// Overhangs: a brick is flagged when nothing holds it down to the
		// base although the finished plan would hold it, for instance a
		// brick laid before the one under it. Parts the plan itself lets
		// span (slabs between walls) are left to the engineer.
		std::vector<brick::Brick> bricks;
		for (const Placed &placed: _placed) {
			bricks.push_back(placed.brick);
		}
		const std::vector<bool> held = supported(bricks);
		_unsupported				 = 0;
		for (std::size_t p = 0; p < _placed.size(); ++p) {
			const bool planned = match[p] < _plan.size();
			_placed[p].unsupported = !held[p]
				&& (!planned || _planHeld[match[p]]);
			if (_placed[p].unsupported) {
				++_unsupported;
			}
		}

		// Colours, rebuilt only when they change.
		for (Placed &placed: _placed) {
			std::uint32_t colour = placed.brick.color & 0xffffff;
			if (_colorMode == 2) {
				colour = placed.defect	   ? 0xe53935
					: placed.unsupported ? 0xff9800
										 : 0x43a047;
			} else {
				if (_colorMode == 1) {
					for (std::size_t i = 0; i < _plan.size(); ++i) {
						if (samePlace(placed.brick, _plan[i])) {
							colour = PhaseColors[_planPhase[i] % PhaseColors.size()];
							break;
						}
					}
				}
				if (placed.defect) {
					colour = mix(colour, 0xff1a1a, 0.65f);
				} else if (placed.unsupported) {
					colour = mix(colour, 0xff9800, 0.6f);
				}
			}
			if (colour != placed.drawn) {
				brick::Brick drawn = placed.brick;
				drawn.color		   = colour;
				removeObject(placed.object);
				placed.object = addObject(drawn, false);
				placed.drawn  = colour;
			}
		}

		// Work packages: progress, the current one, and celebrations.
		std::vector<std::size_t> total(_phaseNames.size(), 0);
		std::vector<std::size_t> built(_phaseNames.size(), 0);
		for (std::size_t i = 0; i < _plan.size(); ++i) {
			++total[_planPhase[i]];
			if (_planBuilt[i]) {
				++built[_planPhase[i]];
			}
		}
		_currentPhase = _phaseNames.size();
		for (std::size_t p = 0; p < _phaseNames.size(); ++p) {
			const bool done = built[p] == total[p];
			if (done && !_phaseDone[p]) {
				_phaseDone[p] = true;
				logEvent("Lot termine : " + _phaseNames[p]);
				_message	 = "Lot termine : " + _phaseNames[p] + " !";
				_messageTime = 4.0f;
				play(Sound::Pop, 1.2f);
			}
			if (!done && _currentPhase == _phaseNames.size()) {
				_currentPhase = p;
			}
		}

		// Drawing: plan ghosts, the cut, the next brick, reserves, crane.
		const glm::mat4 hidden = glm::scale(glm::mat4(1.0f), glm::vec3(0.0f));
		const bool still	   = !_physics.running();
		for (std::size_t i = 0; i < _plan.size(); ++i) {
			const bool show = _showPlan && !_planBuilt[i] && still
				&& _plan[i].y < _cut
				// Only the work package in progress, so the plan of the roof
				// does not hide the walls being built under it.
				&& _planPhase[i] <= _currentPhase;
			_engine.setObjectTransform(
				_planObjects[i],
				show ? _board * brick::restTransform(_plan[i]) : hidden);
		}
		if (still) {
			for (const Placed &placed: _placed) {
				if (placed.age >= DropTime) {
					_engine.setObjectTransform(
						placed.object,
						placed.brick.y < _cut
							? _board * brick::restTransform(placed.brick)
							: hidden);
				}
			}
		}
		std::size_t next = _plan.size();
		for (std::size_t i = 0; i < _plan.size(); ++i) {
			if (!_planBuilt[i] && _planPhase[i] == _currentPhase) {
				next = i;
				break;
			}
		}
		if (next < _plan.size()) {
			brick::Brick target = _plan[next];
			target.color		= 0xffffff;
			const std::string key = target.part;
			if (key != _nextKey) {
				removeObject(_nextObject);
				_nextObject = addObject(target, true);
				_nextKey	= key;
			}
			const bool on = still && _plan[next].y < _cut
				&& std::fmod(_blinkTime, 0.9f) < 0.5f;
			_engine.setObjectTransform(
				_nextObject,
				on ? _board * brick::restTransform(_plan[next]) : hidden);
		} else if (_nextObject != 0) {
			_engine.setObjectTransform(_nextObject, hidden);
		}
		for (const Reserve &reserve: _reserves) {
			_engine.setObjectTransform(
				reserve.object,
				_board * glm::translate(glm::mat4(1.0f), reserve.point));
		}
		if (_craneMast != 0) {
			const glm::mat4 base =
				_board * glm::translate(glm::mat4(1.0f), glm::vec3(-3.0f, -1.2f, -2.5f));
			_engine.setObjectTransform(_craneMast, base);
			_engine.setObjectTransform(
				_craneJib,
				base * glm::translate(glm::mat4(1.0f), glm::vec3(0, 14.8f, 0))
					* glm::rotate(glm::mat4(1.0f), _craneAngle,
								  glm::vec3(0, 1, 0)));
		}
	}

	std::string Workshop::siteReport(void) const
	{
		const std::size_t built =
			static_cast<std::size_t>(std::count(_planBuilt.begin(),
												_planBuilt.end(), true));
		const int percent = _plan.empty()
			? 0
			: static_cast<int>(100 * built / _plan.size());
		std::ostringstream out;
		out << "{\"format\":\"brick-site/1\",\"name\":\"\",\"author\":\"\","
			<< "\"created\":\"\",\"progress\":" << percent
			<< ",\"built\":" << built << ",\"total\":" << _plan.size()
			<< ",\"defects\":" << _defects << ",\"reserves\":"
			<< _reserves.size() << ",\"unsupported\":" << _unsupported
			<< ",\"quake\":{\"done\":" << (_quakeDone ? "true" : "false")
			<< ",\"broken\":" << _quakeBroken << "},\"elapsed_seconds\":"
			<< static_cast<int>(_siteTime * 10.0f) / 10.0 << ",\"phases\":[";
		for (std::size_t p = 0; p < _phaseNames.size(); ++p) {
			std::size_t total = 0;
			std::size_t done  = 0;
			for (std::size_t i = 0; i < _plan.size(); ++i) {
				if (_planPhase[i] == p) {
					++total;
					done += _planBuilt[i] ? 1 : 0;
				}
			}
			out << (p ? "," : "") << "{\"name\":\"" << escapeJson(_phaseNames[p])
				<< "\",\"built\":" << done << ",\"total\":" << total << "}";
		}
		out << "],\"defect_list\":[";
		bool first = true;
		for (const Placed &placed: _placed) {
			if (placed.defect || placed.unsupported) {
				const brick::Brick &b = placed.brick;
				out << (first ? "" : ",") << "{\"part\":\"" << b.part
					<< "\",\"x\":" << b.x << ",\"y\":" << b.y << ",\"z\":" << b.z
					<< ",\"reason\":\""
					<< (b.loose			   ? "mal emboitee"
						: placed.defect ? "hors plan ou mauvaise couleur"
										: "porte-a-faux")
					<< "\"}";
				first = false;
			}
		}
		out << "],\"reserve_list\":[";
		for (std::size_t r = 0; r < _reserves.size(); ++r) {
			const Reserve &reserve = _reserves[r];
			out << (r ? "," : "") << "{\"id\":" << reserve.id
				<< ",\"x\":" << static_cast<int>(reserve.point.x)
				<< ",\"y\":" << static_cast<int>(reserve.point.y / brick::PlateHeight)
				<< ",\"z\":" << static_cast<int>(reserve.point.z) << ",\"note\":\""
				<< escapeJson(reserve.note) << "\"}";
		}
		out << "],\"events\":[";
		for (std::size_t e = 0; e < _events.size(); ++e) {
			out << (e ? "," : "") << "{\"t\":"
				<< static_cast<int>(_events[e].time * 10.0f) / 10.0
				<< ",\"text\":\"" << escapeJson(_events[e].text) << "\"}";
		}
		out << "],\"plan\":[";
		for (std::size_t i = 0; i < _plan.size(); ++i) {
			out << (i ? "," : "")
				<< brickJson(_plan[i], _planBuilt[i] ? "built" : "missing");
		}
		out << "],\"placed\":[";
		for (std::size_t i = 0; i < _placed.size(); ++i) {
			const Placed &placed = _placed[i];
			out << (i ? "," : "")
				<< brickJson(placed.brick, placed.defect		 ? "defect"
											 : placed.unsupported ? "unsupported"
																  : "ok");
		}
		out << "]}";
		return out.str();
	}

	void Workshop::runSiteDemo(float deltaSeconds)
	{
		_siteDemoTime += deltaSeconds;
		const float every = 0.09f;
		// Build up to 85 % of the plan, in plan order, with two mistakes.
		const std::size_t stop = _plan.size() * 85 / 100;
		while (_siteDemoStage == 0 && _siteDemoNext < stop
			   && _siteDemoTime >= every * static_cast<float>(_siteDemoNext + 1)) {
			brick::Brick b = _plan[_siteDemoNext];
			if (_siteDemoNext == _plan.size() / 3) {
				b.color = 0x1b2a34;	   // the wrong colour
				logEvent("Brique posee dans la mauvaise couleur");
			}
			if (_siteDemoNext == _plan.size() * 2 / 3) {
				b.loose	 = true;	// badly fitted
				b.offset = glm::vec3(0.5f, 0.0f, 0.35f);
				logEvent("Brique mal emboitee");
			}
			Placed placed { b, 0, 0.0f };
			placed.object = addObject(b, false);
			_placed.push_back(placed);
			_siteSound = materialSound(b);
			play(Sound::Snap, 0.85f + 0.05f * static_cast<float>(_siteDemoNext % 6));
			if (_siteDemoNext == _plan.size() / 2 && !_placed.empty()) {
				// A reserve on the brick just placed.
				Reserve reserve;
				reserve.id	   = static_cast<int>(_reserves.size()) + 1;
				reserve.point  = brick::centreOf(b)
					+ glm::vec3(0, brick::sizeOf(b).y * 0.5f, 0);
				reserve.object = _engine.addMesh(pinMesh(reserve.id),
												 "default_material", "mesh");
				reserve.note = "Aplomb a verifier";
				_reserves.push_back(reserve);
				logEvent("Reserve n" + std::to_string(reserve.id) + " : "
						 + reserve.note);
			}
			++_siteDemoNext;
		}
		const float built = every * static_cast<float>(stop);
		if (_siteDemoStage == 0 && _siteDemoTime > built + 1.5f) {
			_siteDemoStage = 1;
			setPhysics(true);
			_physics.setQuake(true);
			_quakeDone = true;
			play(Sound::Rumble);
			logEvent("Test de solidite : seisme");
			_message	 = "Test de solidite";
			_messageTime = 3.0f;
		}
		if (_siteDemoStage == 1 && _siteDemoTime > built + 5.0f) {
			_siteDemoStage = 2;
			_physics.setQuake(false);
		}
		if (_siteDemoStage == 2 && _siteDemoTime > built + 7.0f) {
			_siteDemoStage = 3;
			logEvent("Fin du test : " + std::to_string(_quakeBroken)
					 + " liaison(s) cassee(s)");
			setPhysics(false);
			_bridge.request	 = "report";
			_bridge.argument = siteReport();
			_siteDemo		 = false;
			_message		 = "Demo terminee : rapport de chantier genere";
			_messageTime	 = 6.0f;
		}
	}

	void Workshop::setPhysics(bool enabled)
	{
		if (enabled == _physics.running()) {
			return;
		}
		if (enabled) {
			std::vector<brick::Brick> bricks;
			bricks.reserve(_placed.size());
			for (const Placed &placed: _placed) {
				bricks.push_back(placed.brick);
			}
			_physics.start(bricks);
			_message = "Physique active : P pousse, T secoue, G revient";
		} else {
			_physics.stop();
			for (const Placed &placed: _placed) {
				_engine.setObjectTransform(
					placed.object, _board * brick::restTransform(placed.brick));
			}
			_message = "Retour a la construction";
		}
		_messageTime = 3.0f;
	}

	void Workshop::pushUnderCursor(void)
	{
		setPhysics(true);
		glm::vec3 point;
		glm::vec3 normal;
		int hit = -2;
		if (!pick(point, normal, hit) || hit < 0) {
			return;
		}
		glm::vec3 direction = -normal;
		direction.y			= 0.0f;
		if (glm::length(direction) < 1e-3f) {
			direction = glm::vec3(0, 0, -1);
		}
		play(Sound::Thud);
		_physics.push(static_cast<std::size_t>(hit), glm::normalize(direction),
					  6.0f);
	}

	void Workshop::handle(const std::shared_ptr<utility::event::Event> &event)
	{
		using utility::event::KeyboardEvent;
		using utility::event::MouseButtonEvent;
		using utility::event::MouseMotionEvent;
		using utility::event::MouseWheelEvent;

		// Any input stops the turntable started by idleness.
		_idle = 0.0f;

		if (auto motion = std::dynamic_pointer_cast<MouseMotionEvent>(event)) {
			const auto position = motion->getPosition();
			_mouse				= glm::vec2(position.x, position.y);
			return;
		}
		if (auto button = std::dynamic_pointer_cast<MouseButtonEvent>(event)) {
			const auto position = button->getPosition();
			_mouse				= glm::vec2(position.x, position.y);
			if (button->isButtonPressed()
				&& button->getButton() == MouseButtonEvent::Button::Left) {
				updateGhost();
				place();
			}
			return;
		}
		if (auto wheel = std::dynamic_pointer_cast<MouseWheelEvent>(event)) {
			const float offset = wheel->getOffset().y;
			if (offset > 0) {
				_partIndex = (_partIndex + 1) % brick::Parts.size();
			} else if (offset < 0) {
				_partIndex = (_partIndex + brick::Parts.size() - 1)
					% brick::Parts.size();
			}
			return;
		}
		auto key = std::dynamic_pointer_cast<KeyboardEvent>(event);
		if (!key || !key->getIsDownEvent() || key->getIsRepeatEvent()) {
			return;
		}
		press(static_cast<std::int32_t>(key->getKeycode()));
	}

	void Workshop::press(std::int32_t code)
	{
		using Key = utility::event::KeyboardEvent::KeyCode;
		const auto keycode = static_cast<Key>(code);
		switch (keycode) {
			case Key::Num1:
			case Key::Num2:
			case Key::Num3:
			case Key::Num4:
			case Key::Num5:
			case Key::Num6:
				_colorIndex = static_cast<std::size_t>(
					code - static_cast<std::int32_t>(Key::Num1));
				break;
			case Key::Tab:
				_partIndex = (_partIndex + 1) % brick::Parts.size();
				break;
			case Key::R:
				_rotation = (_rotation + 90) % 360;
				break;
			case Key::F:
				_looseMode	 = !_looseMode;
				_message	 = _looseMode ? "Mode mal emboite : la brique ne "
											"tient pas, elle tombera"
										  : "Mode emboite";
				_messageTime = 3.0f;
				break;
			case Key::X:
			case Key::Delete:
				removeUnderCursor();
				break;
			case Key::Z:
				undo();
				break;
			case Key::G:
				setPhysics(!_physics.running());
				break;
			case Key::P:
				pushUnderCursor();
				break;
			case Key::T:
				setPhysics(true);
				_physics.setQuake(!_physics.quake());
				if (_site && _physics.quake()) {
					_quakeDone = true;
					logEvent("Test de solidite : seisme");
				}
				if (_physics.quake()) {
					play(Sound::Rumble);
				}
				_message	 = _physics.quake() ? "Seisme !" : "Le calme revient";
				_messageTime = 3.0f;
				break;
			case Key::N:
				clear();
				_message	 = "Nouvelle construction";
				_messageTime = 3.0f;
				break;
			case Key::F1:
				_bridge.request = "save";
				break;
			case Key::F2:
				_bridge.request = "publish";
				break;
			case Key::L:
				_bridge.request = "load";
				break;
			case Key::H:
				_showPlan = !_showPlan;
				break;
			case Key::F3:
				if (_site) {
					_bridge.request	 = "report";
					_bridge.argument = siteReport();
				}
				break;
			case Key::Minus:
				setZoom(_zoom / 1.2f);
				break;
			case Key::Equals:
				setZoom(_zoom * 1.2f);
				break;
			case Key::B:
				_bridge.request = "browse";
				break;
			case Key::M:
				if (_site) {
					// Restart the plan and let the site build itself.
					const std::vector<brick::Brick> plan = _plan;
					startSite(plan);
					_siteDemo	   = true;
					_siteDemoTime  = 0.0f;
					_siteDemoNext  = 0;
					_siteDemoStage = 0;
					logEvent("Demo : le chantier se construit");
				} else {
					startDemo();
				}
				break;
			case Key::U:
				addReserve();
				break;
			case Key::Num7:
				_colorMode = (_colorMode + 1) % 3;
				break;
			case Key::Num9:
				_cut = std::max(3, _cut - 3);
				break;
			case Key::Num0:
				_cut = std::min(MaxHeight, _cut + 3);
				break;
			case Key::O:
				_turntable	 = !_turntable;
				_message	 = _turntable ? "Plateau tournant" : "Plateau fixe";
				_messageTime = 2.0f;
				break;
			case Key::C:
				eyedropper();
				break;
			case Key::V:
				paint();
				break;
			case Key::Y:
				_mirror		 = !_mirror;
				_message	 = _mirror ? "Symetrie : chaque brique a sa jumelle"
									   : "Symetrie coupee";
				_messageTime = 3.0f;
				break;
			case Key::K:
				explode();
				break;
			case Key::J:
				setSky(!_night);
				break;
			case Key::I:
				inspire();
				break;
			default:
				break;
		}
	}

	std::string Workshop::serialize(void) const
	{
		std::ostringstream out;
		for (const Placed &placed: _placed) {
			const brick::Brick &b = placed.brick;
			out << b.part << ' ' << b.x << ' ' << b.y << ' ' << b.z << ' '
				<< b.rot << ' ' << hex(b.color) << ' ' << (b.loose ? 1 : 0)
				<< '\n';
		}
		return out.str();
	}

	void Workshop::loadBuild(const std::string &lines, bool guided)
	{
		std::vector<brick::Brick> bricks;
		std::istringstream in(lines);
		std::string line;
		// Shared builds come from the network: skip any brick that does not
		// fit on the board, and stop at MaxBricks.
		while (std::getline(in, line) && bricks.size() < MaxBricks) {
			std::istringstream fields(line);
			brick::Brick b;
			std::string color;
			int loose = 0;
			if (!(fields >> b.part >> b.x >> b.y >> b.z >> b.rot >> color)) {
				continue;
			}
			fields >> loose;
			if (brick::findPart(b.part) == nullptr || color.empty()
				|| color.size() > 6
				|| color.find_first_not_of("0123456789abcdefABCDEF")
					!= std::string::npos
				|| (b.rot != 0 && b.rot != 90 && b.rot != 180 && b.rot != 270)) {
				continue;
			}
			const auto [width, depth] = brick::footprint(b);
			// Compared without adding, so huge values cannot overflow.
			if (b.x < 0 || b.z < 0 || b.x > brick::BaseSize - width
				|| b.z > brick::BaseSize - depth || b.y < 0
				|| b.y > MaxHeight - brick::heightOf(b)) {
				continue;
			}
			b.color	 = static_cast<std::uint32_t>(std::stoul(color, nullptr, 16));
			b.loose	 = loose != 0;
			b.offset = b.loose ? glm::vec3(0.5f, 0.0f, 0.35f) : glm::vec3(0.0f);
			bricks.push_back(b);
		}
		// "#briques": back to the brick interface, on an empty board.
		if (lines.rfind("#briques", 0) == 0) {
			clear();
			setZoom(1.0f);
			_message	 = "Mode briques : construis librement";
			_messageTime = 4.0f;
			return;
		}
		// "#chantier" on the first line: the build is a plan for site mode.
		if (lines.rfind("#chantier", 0) == 0) {
			startSite(bricks);
			// BRICK_DEMO=chantier: the site builds itself, for a presentation.
			if (const char *demo = std::getenv("BRICK_DEMO");
				demo != nullptr && std::string(demo) == "chantier") {
				_siteDemo = true;
			}
			return;
		}
		clear();
		_chronoRunning = false;
		_chrono		   = 0.0f;
		if (guided) {
			_guide	   = bricks;
			_guideStep = 0;
			_message   = "Refais la construction : " + std::to_string(bricks.size())
				+ " briques";
		} else {
			for (const brick::Brick &b: bricks) {
				Placed placed { b, 0 };
				placed.object = addObject(b, false);
				_placed.push_back(placed);
			}
			_message = "Construction chargee : " + std::to_string(bricks.size())
				+ " briques";
		}
		_messageTime = 4.0f;
		fitToBuild();
	}

	void Workshop::syncBridge(void)
	{
		_bridge.bricks = serialize();
		if (!_bridge.incoming.empty()) {
			const std::string incoming = _bridge.incoming;
			const bool guided		   = _bridge.incomingGuided;
			_bridge.incoming.clear();
			loadBuild(incoming, guided);
		}
		if (!_bridge.message.empty()) {
			_message	 = _bridge.message;
			_messageTime = 5.0f;
			_bridge.message.clear();
		}
	}

	void Workshop::startDemo(void)
	{
		clear();
		_demo	  = true;
		_demoTime = 0.0f;
		_demoNext = 0;
		_message  = "Demo : on construit, on pousse, puis seisme";
		_messageTime = 4.0f;
	}

	void Workshop::runDemo(float deltaSeconds)
	{
		// A solid staggered wall, a thin one-stud tower and a badly fitted
		// brick on top of it, placed one by one.
		static const std::vector<brick::Brick> scene = [] {
			std::vector<brick::Brick> bricks;
			for (int layer = 0; layer < 5; ++layer) {
				const int shift = layer % 2 == 0 ? 0 : 2;
				for (int i = 0; i < 3; ++i) {
					brick::Brick b;
					b.part	= "2x4";
					b.rot	= 90;
					b.x		= 3 + shift + i * 4;
					b.y		= layer * 3;
					b.z		= 14;
					b.color = layer % 2 == 0 ? 0xc91a09 : 0xf2cd37;
					bricks.push_back(b);
				}
			}
			for (int layer = 0; layer < 8; ++layer) {
				brick::Brick b;
				b.part	= "1x1";
				b.x		= 9;
				b.y		= layer * 3;
				b.z		= 6;
				b.color = layer % 2 == 0 ? 0x0055bf : 0xf4f4f4;
				bricks.push_back(b);
			}
			brick::Brick loose;
			loose.part	 = "2x2";
			loose.x		 = 16;
			loose.y		 = 0;
			loose.z		 = 5;
			loose.color	 = 0x237841;
			bricks.push_back(loose);
			loose.part	 = "2x4";
			loose.y		 = 3;
			loose.color	 = 0xf2cd37;
			loose.loose	 = true;
			loose.offset = glm::vec3(0.5f, 0.0f, 0.35f);
			bricks.push_back(loose);
			return bricks;
		}();

		_demoTime += deltaSeconds;
		const float placeEvery = 0.12f;
		while (_demoNext < scene.size()
			   && _demoTime >= placeEvery * static_cast<float>(_demoNext + 1)) {
			Placed placed { scene[_demoNext], 0, 0.0f };
			placed.object = addObject(placed.brick, false);
			play(Sound::Snap,
				 0.9f + 0.05f * static_cast<float>(_demoNext % 5));
			_placed.push_back(placed);
			++_demoNext;
		}
		const float built = placeEvery * static_cast<float>(scene.size());
		if (_demoTime >= built + 1.0f && !_physics.running()) {
			setPhysics(true);
			_message = "Physique : la brique mal emboitee tombe";
		}
		if (_demoTime >= built + 3.0f && _demoNext == scene.size()) {
			// Push the top of the thin tower.
			_physics.push(15 + 7, glm::vec3(1, 0, 0), 6.0f);
			play(Sound::Thud);
			_message	 = "On pousse le haut de la tour";
			_messageTime = 2.5f;
			++_demoNext;
		}
		if (_demoTime >= built + 5.5f && !_physics.quake()) {
			_physics.setQuake(true);
			play(Sound::Rumble);
			_message	 = "Seisme ! Le mur bien emboite tient";
			_messageTime = 4.0f;
		}
		if (_demoTime >= built + 10.0f) {
			_physics.setQuake(false);
			_demo		 = false;
			_message	 = "Fin de la demo : G pour revenir a la construction";
			_messageTime = 5.0f;
		}
	}

	void Workshop::frame(float deltaSeconds)
	{
		if (!_boardPlaced) {
			placeBoard();
			if (const char *demo = std::getenv("BRICK_DEMO");
				demo != nullptr && demo[0] == '1') {
				startDemo();
			}
		}
		syncBridge();
		if (_demo) {
			runDemo(deltaSeconds);
		}

		// BRICK_CLICK="x,y": one left click at that pixel, 2 s after the
		// start. Lets a script check picking and placing without a person.
		if (const char *click = std::getenv("BRICK_CLICK");
			click != nullptr && !_clickDone) {
			_clickTime += deltaSeconds;
			float x = 0;
			float y = 0;
			if (_clickTime > 2.0f && std::sscanf(click, "%f,%f", &x, &y) == 2) {
				_mouse = glm::vec2(x, y);
				updateGhost();
				place();
				_clickDone = true;
				std::cout << "[brick] click at " << x << "," << y << ": "
						  << _placed.size() << " brick(s)" << std::endl;
			}
		}

		// In rebuild mode the next brick is picked for the player.
		if (!_guide.empty() && _guideStep < _guide.size()) {
			const brick::Brick &next = _guide[_guideStep];
			_partIndex				 = partIndexOf(next.part);
			for (std::size_t i = 0; i < Palette.size(); ++i) {
				if (Palette[i].rgb == (next.color & 0xffffff)) {
					_colorIndex = i;
				}
			}
			_rotation  = next.rot;
			_looseMode = next.loose;
		}

		if (_physics.running()) {
			_physics.step(deltaSeconds);
			for (std::size_t i = 0; i < _placed.size(); ++i) {
				_engine.setObjectTransform(_placed[i].object,
										   _board * _physics.transform(i));
			}
		}
		playScriptedKeys(deltaSeconds);

		// Bricks of an inspiration drop in one by one.
		if (!_queue.empty() && !_physics.running()) {
			_queueTime += deltaSeconds;
			while (!_queue.empty() && _queueTime >= 0.07f) {
				_queueTime -= 0.07f;
				Placed placed { _queue.front(), 0, 0.0f };
				placed.object = addObject(placed.brick, false);
				_placed.push_back(placed);
				_queue.erase(_queue.begin());
				play(Sound::Snap,
					 0.85f + 0.06f * static_cast<float>(_placed.size() % 6));
				if (_queue.empty()) {
					puff(placed.brick, 10, false);
				}
			}
		}

		if (_chronoRunning) {
			_chrono += deltaSeconds;
		}

		// Turntable: on with O, or after 12 s without input.
		_idle += deltaSeconds;
		if (_turntable || (_idle > 12.0f && _guide.empty())) {
			setBoardAngle(_spin + deltaSeconds * 0.35f);
		}

		animate(deltaSeconds);
		if (_physics.running() && _physics.brokenCount() > _lastBroken) {
			_lastBroken = _physics.brokenCount();
			if (_thudCooldown <= 0.0f) {
				play(Sound::Thud,
					 0.8f + 0.1f * static_cast<float>(_lastBroken % 5));
				_thudCooldown = 0.15f;
			}
		}
		if (!_physics.running()) {
			_lastBroken = 0;
		}
		_thudCooldown = std::max(0.0f, _thudCooldown - deltaSeconds);
		updateGhost();
		if (_site) {
			_siteTime += deltaSeconds;
			_craneAngle += deltaSeconds * 0.25f;
			if (_physics.running()) {
				_quakeBroken = std::max(_quakeBroken, _physics.brokenCount());
			}
			if (_siteDemo) {
				runSiteDemo(deltaSeconds);
			}
			evaluateSite();
		} else {
			const glm::mat4 hidden = glm::scale(glm::mat4(1.0f), glm::vec3(0.0f));
			for (const std::size_t object: { _craneMast, _craneJib, _nextObject }) {
				if (object != 0) {
					_engine.setObjectTransform(object, hidden);
				}
			}
		}

		// The next brick of a rebuild blinks where it goes.
		_blinkTime += deltaSeconds;
		const bool guiding = !_guide.empty() && _guideStep < _guide.size()
			&& !_physics.running();
		if (guiding) {
			brick::Brick next = _guide[_guideStep];
			next.color		  = 0xffffff;
			const std::string key = next.part + "target";
			if (key != _targetKey) {
				removeObject(_targetObject);
				_targetObject = addObject(next, true);
				_targetKey	  = key;
			}
		}
		if (_targetObject != 0) {
			const bool on = guiding && std::fmod(_blinkTime, 0.8f) < 0.45f;
			_engine.setObjectTransform(
				_targetObject,
				on ? _board * brick::restTransform(_guide[_guideStep])
				   : glm::scale(glm::mat4(1.0f), glm::vec3(0.0f)));
		}
		_messageTime = std::max(0.0f, _messageTime - deltaSeconds);
		if (_messageTime <= 0.0f && !_guide.empty()) {
			_messageTime = 0.0f;
		}
	}

	void Workshop::hide(void)
	{
		const glm::mat4 hidden = glm::scale(glm::mat4(1.0f), glm::vec3(0.0f));
		std::vector<std::size_t> objects { _baseObject, _terrainObject, _skyObject,
										   _ghostObject, _targetObject, _floorPlan,
										   _craneMast, _craneJib, _nextObject };
		for (const Placed &placed: _placed) {
			objects.push_back(placed.object);
		}
		for (const Particle &particle: _particles) {
			objects.push_back(particle.object);
		}
		for (const Reserve &reserve: _reserves) {
			objects.push_back(reserve.object);
		}
		objects.insert(objects.end(), _planObjects.begin(), _planObjects.end());
		for (const std::size_t object: objects) {
			if (object != 0) {
				_engine.setObjectTransform(object, hidden);
			}
		}
	}

	std::string Workshop::status(void) const
	{
		std::string line = std::string(brick::Parts[_partIndex].id) + " "
			+ Palette[_colorIndex].name
			+ (_site ? std::string() : " | " + std::to_string(_placed.size()) + " briques");
		if (_rotation != 0) {
			line += " | tournee " + std::to_string(_rotation);
		}
		if (_looseMode) {
			line += " | MAL EMBOITE";
		}
		if (_physics.running()) {
			line += " | PHYSIQUE";
			if (_physics.quake()) {
				line += " SEISME";
			}
			if (_physics.brokenCount() > 0) {
				line += " | " + std::to_string(_physics.brokenCount())
					+ " liaisons cassees";
			}
		}
		if (_site) {
			const auto built = static_cast<std::size_t>(
				std::count(_planBuilt.begin(), _planBuilt.end(), true));
			line += " | CHANTIER "
				+ std::to_string(_plan.empty() ? 0 : 100 * built / _plan.size())
				+ " %";
			if (_currentPhase < _phaseNames.size()) {
				line += " | " + _phaseNames[_currentPhase];
			}
			line += " | " + std::to_string(_defects) + " malf.";
			if (_unsupported > 0) {
				line += " | " + std::to_string(_unsupported) + " p-a-f";
			}
			if (!_reserves.empty()) {
				line += " | " + std::to_string(_reserves.size()) + " res.";
			}
			if (_colorMode == 1) {
				line += " | vue par lot";
			} else if (_colorMode == 2) {
				line += " | vue statut";
			}
			if (_cut < MaxHeight) {
				line += " | coupe " + std::to_string(_cut / 3);
			}
		}
		if (_mirror) {
			line += " | SYMETRIE";
		}
		if (!_guide.empty()) {
			line += " | etape " + std::to_string(std::min(_guideStep + 1, _guide.size()))
				+ "/" + std::to_string(_guide.size());
			if (_chronoRunning || _chrono > 0.0f) {
				char text[32];
				std::snprintf(text, sizeof(text), " | %.1f s", _chrono);
				line += text;
			}
		}
		if (_messageTime > 0.0f && !_message.empty()) {
			line += "  >  " + _message;
		}
		return line;
	}
}	 // namespace app::desktop
