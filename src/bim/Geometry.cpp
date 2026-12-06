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

#include "bim/Geometry.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace bim
{
	namespace
	{
		constexpr std::uint32_t Basalte	   = 0x1c2a2e;
		constexpr std::uint32_t Safran	   = 0xe4982b;
		constexpr std::uint32_t Lagon	   = 0x4fb0aa;
		constexpr std::uint32_t LagonPale  = 0xd6efea;
		constexpr std::uint32_t LagonClair = 0x9fdad1;
		constexpr std::uint32_t SableSol   = 0xe9e2d3;
		constexpr std::uint32_t Grass	   = 0xb4bd9c;
		constexpr float Pi				   = 3.14159265f;

		glm::vec3 at(glm::vec2 plan, float altitude)
		{
			return toWorld(plan, altitude);
		}

		glm::vec3 worldNormal(glm::vec2 plan)
		{
			return { plan.x, 0.0f, -plan.y };
		}

		float cross2(glm::vec2 a, glm::vec2 b)
		{
			return a.x * b.y - a.y * b.x;
		}

		/// Intersection of the lines p + t d and q + s e (q if parallel).
		glm::vec2 intersect(glm::vec2 p, glm::vec2 d, glm::vec2 q, glm::vec2 e)
		{
			const float den = cross2(d, e);
			if (std::abs(den) < 1e-6f) {
				return q;
			}
			const float t = cross2(q - p, e) / den;
			return p + d * t;
		}

		/// The look and colour of a material id.
		struct Finish {
			Look look		  = Look::Plain;
			std::uint32_t rgb = 0xb0b0b0;
		};

		Finish finishOf(const Model &model, const std::string &id)
		{
			const Material *m = model.material(id);
			if (m == nullptr) {
				return {};
			}
			return { lookOf(m->code), m->rgb };
		}

		/// A polyline with its segment frames and mitred offset lines.
		struct Polyline {
			std::vector<glm::vec2> a, b, u, n;
			std::vector<float> length;
			int count	= 0;
			bool closed = false;

			explicit Polyline(const std::vector<glm::vec2> &points,
							  bool isClosed)
				: closed(isClosed)
			{
				const int size = static_cast<int>(points.size());
				count		   = size < 2 ? 0 : (closed ? size : size - 1);
				for (int i = 0; i < count; ++i) {
					const glm::vec2 p = points[static_cast<std::size_t>(i)];
					const glm::vec2 q =
						points[static_cast<std::size_t>((i + 1) % size)];
					const float l	   = glm::length(q - p);
					const glm::vec2 dir = l > 1e-6f ? (q - p) / l
													: glm::vec2(1, 0);
					a.push_back(p);
					b.push_back(q);
					u.push_back(dir);
					n.push_back({ -dir.y, dir.x });
					length.push_back(l);
				}
			}

			bool startJoint(int i) const
			{
				return closed || i > 0;
			}
			bool endJoint(int i) const
			{
				return closed || i < count - 1;
			}

			/// The point at distance s along segment i, offset d along its
			/// left normal; mitred with the neighbour at the joints.
			glm::vec2 point(int i, float d, float s) const
			{
				const auto k = static_cast<std::size_t>(i);
				const glm::vec2 base = a[k] + n[k] * d;
				if (s <= 1e-5f && startJoint(i)) {
					const auto j =
						static_cast<std::size_t>((i - 1 + count) % count);
					return intersect(base, u[k], a[j] + n[j] * d, u[j]);
				}
				if (s >= length[k] - 1e-5f && endJoint(i)) {
					const auto j = static_cast<std::size_t>((i + 1) % count);
					return intersect(base, u[k], a[j] + n[j] * d, u[j]);
				}
				return base + u[k] * s;
			}
		};

		/// The faces and layers of a wall across its thickness.
		struct WallSection {
			float thickness = 0.0f;
			float dl = 0.0f, dr = 0.0f;	   ///< Left and right faces
			float fe = 0.0f;			   ///< Exterior face
			float e	 = 1.0f;			   ///< Side of the exterior face
			std::vector<float> bounds;	   ///< Exterior face to interior
			std::vector<Finish> finish;	   ///< One per layer
			std::vector<bool> core;
		};

		WallSection sectionOf(const Model &model, const Wall &wall)
		{
			WallSection section;
			const WallType *type = model.wallType(wall.type);
			if (type == nullptr || type->layers.empty()) {
				section.thickness = 0.2f;
				section.finish.push_back({});
				section.core.push_back(true);
			} else {
				section.thickness = type->thickness();
				for (const Layer &layer: type->layers) {
					section.finish.push_back(finishOf(model, layer.material));
					section.core.push_back(layer.core);
				}
			}
			const float t = section.thickness;
			section.e	  = wall.closed ? -1.0f : 1.0f;
			if (wall.reference == "exterior") {
				section.fe = 0.0f;
			} else if (wall.reference == "interior") {
				section.fe = section.e * t;
			} else {
				section.fe = section.e * t * 0.5f;
			}
			const float fi = section.fe - section.e * t;
			section.dl	   = std::max(section.fe, fi);
			section.dr	   = std::min(section.fe, fi);
			float cumulated = 0.0f;
			section.bounds.push_back(section.fe);
			// Same condition as above: one bound per finish, plus one.
			if (type != nullptr && !type->layers.empty()) {
				for (const Layer &layer: type->layers) {
					cumulated += layer.thickness;
					section.bounds.push_back(section.fe
											 - section.e * cumulated);
				}
			} else {
				section.bounds.push_back(fi);
			}
			return section;
		}

		/// A box of wall between s0 and s1 along a segment, z relative to
		/// the level's floor.
		struct Piece {
			int segment = 0;
			float s0 = 0, s1 = 0, z0 = 0, z1 = 0;
			bool capStart = false, capEnd = false, bottom = false;
		};

		/// An opening clipped to its wall: s0..s1 along, v0..v1 up.
		struct Bay {
			const Opening *opening = nullptr;
			float s0 = 0, s1 = 0, v0 = 0, v1 = 0;
		};

		std::vector<Bay> baysOf(const Model &model, const Wall &wall,
								const Polyline &line, int segment)
		{
			std::vector<Bay> bays;
			const float top = wall.base + wall.height;
			for (const Opening &o: model.openings) {
				if (o.wall != wall.id || o.segment != segment) {
					continue;
				}
				Bay bay;
				bay.opening = &o;
				bay.s0		= std::max(0.0f, o.offset);
				bay.s1		= std::min(line.length[static_cast<std::size_t>(segment)],
									   o.offset + o.width);
				bay.v0		= std::max(wall.base, o.sill);
				bay.v1		= std::min(top, o.sill + o.height);
				if (bay.s1 - bay.s0 > 1e-4f && bay.v1 - bay.v0 > 1e-4f) {
					bays.push_back(bay);
				}
			}
			std::sort(bays.begin(), bays.end(), [](const Bay &x, const Bay &y) {
				return x.s0 < y.s0;
			});
			return bays;
		}

		std::vector<Piece> piecesOf(const Model &model, const Wall &wall,
									const Polyline &line, float cut)
		{
			std::vector<Piece> pieces;
			const float base = wall.base;
			float top		 = wall.base + wall.height;
			if (cut > 0.0f) {
				top = std::min(top, cut);
				if (top <= base + 1e-4f) {
					return pieces;
				}
			}
			for (int i = 0; i < line.count; ++i) {
				const float length = line.length[static_cast<std::size_t>(i)];
				float cursor	   = 0.0f;
				for (const Bay &bay: baysOf(model, wall, line, i)) {
					if (bay.s0 - cursor > 1e-4f) {
						pieces.push_back({ i, cursor, bay.s0, base, top,
										   cursor > 0.0f || !line.startJoint(i),
										   true, false });
					}
					if (bay.v0 - base > 1e-4f) {
						pieces.push_back({ i, bay.s0, bay.s1, base,
										   std::min(bay.v0, top), false, false,
										   false });
					}
					if (top - bay.v1 > 1e-4f) {
						pieces.push_back({ i, bay.s0, bay.s1, bay.v1, top,
										   false, false, true });
					}
					cursor = std::max(cursor, bay.s1);
				}
				if (length - cursor > 1e-4f) {
					pieces.push_back({ i, cursor, length, base, top,
									   cursor > 0.0f || !line.startJoint(i),
									   !line.endJoint(i), false });
				}
			}
			return pieces;
		}

		/// Writes the parts of the model.
		class Builder
		{
			public:
			Builder(const Model &model, const BuildOptions &options)
				: _model(model)
				, _options(options)
			{
			}

			std::vector<Part> parts;

			void run(void)
			{
				for (const Wall &wall: _model.walls) {
					if (wanted(wall.level)) {
						buildWall(wall);
					}
				}
				for (const Opening &o: _model.openings) {
					const Wall *wall = _model.wall(o.wall);
					if (wall != nullptr && wanted(wall->level)) {
						buildOpening(o, *wall);
					}
				}
				for (const Slab &slab: _model.slabs) {
					if (wanted(slab.level) && !(plan() && slab.top > 0.5f)) {
						buildSlab(slab);
					}
				}
				for (const Room &room: _model.rooms) {
					if (wanted(room.level)) {
						buildRoom(room);
					}
				}
				for (const Column &column: _model.columns) {
					if (wanted(column.level)) {
						buildColumn(column);
					}
				}
				for (const Beam &beam: _model.beams) {
					if (wanted(beam.level) && !plan()) {
						buildBeam(beam);
					}
				}
				for (const Roof &roof: _model.roofs) {
					if (wanted(roof.level) && !plan()) {
						buildRoof(roof);
					}
				}
				for (Part &part: parts) {
					bound(part);
				}
			}

			private:
			const Model &_model;
			const BuildOptions &_options;

			bool plan(void) const
			{
				return _options.cut > 0.0f;
			}

			bool wanted(const std::string &level) const
			{
				return _options.level.empty() || _options.level == level;
			}

			Part &newPart(const std::string &element, const std::string &level,
						  PartLayer layer)
			{
				parts.push_back({});
				Part &part	  = parts.back();
				part.element = element;
				part.level	  = level;
				part.layer	  = layer;
				return part;
			}

			static void bound(Part &part)
			{
				glm::vec3 lo(std::numeric_limits<float>::max());
				glm::vec3 hi(-std::numeric_limits<float>::max());
				for (const Vertex &v: part.mesh.vertices) {
					lo = glm::min(lo, v.position);
					hi = glm::max(hi, v.position);
				}
				if (part.mesh.vertices.empty()) {
					lo = hi = glm::vec3(0.0f);
				}
				part.lo = lo;
				part.hi = hi;
			}

			/// Progress and selection on a builder.
			void style(MeshBuilder &builder, const std::string &id,
					   Status status) const
			{
				builder.forcedLook = -1;
				builder.tintAmount = 0.0f;
				builder.glow	   = 0.0f;
				if (_options.progress) {
					if (status == Status::Todo) {
						builder.forcedLook = static_cast<int>(Look::Ghost);
						builder.tint	   = 0xe9dcc4;
						builder.tintAmount = 0.55f;
					} else if (status == Status::Doing) {
						builder.tint	   = Safran;
						builder.tintAmount = 0.45f;
					}
				}
				if (!_options.selected.empty() && _options.selected == id) {
					builder.glow = 0.05f;
				}
			}

			std::uint32_t edgeColour(const std::string &id,
									 Status status) const
			{
				if (!_options.selected.empty() && _options.selected == id) {
					return Safran;
				}
				if (_options.progress && status == Status::Checked) {
					return Lagon;
				}
				if (_options.progress && status == Status::Todo) {
					return 0xc9c0ae;
				}
				return Basalte;
			}

			float edgeSize(const std::string &id) const
			{
				const bool selected =
					!_options.selected.empty() && _options.selected == id;
				return _options.edge + (selected ? 0.012f : 0.0f);
			}

			/// An architect's edge: an unlit bar.
			void edge(MeshBuilder &builder, const glm::vec3 &a,
					  const glm::vec3 &b, std::uint32_t rgb, float size)
			{
				if (size <= 0.0f) {
					return;
				}
				const int forced	= builder.forcedLook;
				const float tinted	= builder.tintAmount;
				const Look look		= builder.look;
				builder.forcedLook	= -1;
				builder.tintAmount	= 0.0f;
				builder.look		= Look::Unlit;
				builder.bar(a, b, size, rgb);
				builder.forcedLook = forced;
				builder.tintAmount = tinted;
				builder.look	   = look;
			}

			// -- walls ------------------------------------------------------

			void buildWall(const Wall &wall)
			{
				const Polyline line(wall.points, wall.closed);
				const WallSection section = sectionOf(_model, wall);
				const float elevation	  = _model.elevation(wall.level);
				Part &part = newPart(wall.id, wall.level, PartLayer::Structure);
				MeshBuilder builder(part.mesh);
				style(builder, wall.id, wall.status);
				const std::uint32_t edgeRgb = edgeColour(wall.id, wall.status);
				const float edgeWidth		= edgeSize(wall.id);
				const float floorAo = wall.base <= 0.01f ? elevation : -1e4f;
				const float ceilAo	= elevation + wall.base + wall.height;
				const std::size_t layers = section.finish.size();
				// Faces: which layer shows on the left and on the right.
				const std::size_t leftLayer = section.e > 0 ? 0 : layers - 1;
				const std::size_t rightLayer = section.e > 0 ? layers - 1 : 0;

				for (const Piece &piece:
					 piecesOf(_model, wall, line, _options.cut)) {
					const int i		   = piece.segment;
					const auto k	   = static_cast<std::size_t>(i);
					const glm::vec3 nL = worldNormal(line.n[k]);
					const glm::vec3 uW = worldNormal(line.u[k]);
					const float z0	   = elevation + piece.z0;
					const float z1	   = elevation + piece.z1;
					auto P = [&](float d, float s) {
						return line.point(i, d, s);
					};

					builder.look = section.finish[leftLayer].look;
					builder.wallFace(P(section.dl, piece.s0),
									 P(section.dl, piece.s1), z0, z1, nL,
									 section.finish[leftLayer].rgb, floorAo,
									 ceilAo);
					builder.look = section.finish[rightLayer].look;
					builder.wallFace(P(section.dr, piece.s0),
									 P(section.dr, piece.s1), z0, z1, -nL,
									 section.finish[rightLayer].rgb, floorAo,
									 ceilAo);
					// Top (and underside of lintels): one band per layer,
					// the build-up an architect reads on a plan.
					for (std::size_t l = 0; l < layers; ++l) {
						const float d0 = section.bounds[l];
						const float d1 = section.bounds[l + 1];
						const Finish &f = section.finish[l];
						const bool cutCore = plan() && section.core[l]
							&& section.thickness > 0.1f;
						builder.look = cutCore ? Look::Poche
							: plan()		   ? Look::Plain
											   : f.look;
						const std::uint32_t topRgb = plan() && section.thickness <= 0.1f
							? Basalte
							: f.rgb;
						builder.quad(at(P(d0, piece.s0), z1), at(P(d0, piece.s1), z1),
									 at(P(d1, piece.s1), z1), at(P(d1, piece.s0), z1),
									 { 0, 1, 0 }, topRgb);
						if (piece.bottom) {
							builder.look = f.look;
							builder.quad(at(P(d0, piece.s0), z0),
										 at(P(d0, piece.s1), z0),
										 at(P(d1, piece.s1), z0),
										 at(P(d1, piece.s0), z0), { 0, -1, 0 },
										 shade(f.rgb, 0.9f));
						}
						// Reveals and wall ends.
						builder.look = f.look;
						if (piece.capStart) {
							builder.quad(at(P(d0, piece.s0), z0),
										 at(P(d1, piece.s0), z0),
										 at(P(d1, piece.s0), z1),
										 at(P(d0, piece.s0), z1), -uW,
										 shade(f.rgb, 0.9f));
						}
						if (piece.capEnd) {
							builder.quad(at(P(d0, piece.s1), z0),
										 at(P(d1, piece.s1), z0),
										 at(P(d1, piece.s1), z1),
										 at(P(d0, piece.s1), z1), uW,
										 shade(f.rgb, 0.9f));
						}
					}
					if (plan()) {
						continue;
					}
					// Edges: top lines, reveals, lintel undersides.
					for (const float d: { section.dl, section.dr }) {
						edge(builder, at(P(d, piece.s0), z1),
							 at(P(d, piece.s1), z1), edgeRgb, edgeWidth);
						if (piece.bottom) {
							edge(builder, at(P(d, piece.s0), z0),
								 at(P(d, piece.s1), z0), edgeRgb, edgeWidth);
						}
						if (piece.capStart) {
							edge(builder, at(P(d, piece.s0), z0),
								 at(P(d, piece.s0), z1), edgeRgb, edgeWidth);
						}
						if (piece.capEnd) {
							edge(builder, at(P(d, piece.s1), z0),
								 at(P(d, piece.s1), z1), edgeRgb, edgeWidth);
						}
					}
					if (piece.capStart || piece.bottom) {
						edge(builder, at(P(section.dl, piece.s0), piece.bottom ? z0 : z1),
							 at(P(section.dr, piece.s0), piece.bottom ? z0 : z1),
							 edgeRgb, edgeWidth);
					}
					if (piece.capEnd || piece.bottom) {
						edge(builder, at(P(section.dl, piece.s1), piece.bottom ? z0 : z1),
							 at(P(section.dr, piece.s1), piece.bottom ? z0 : z1),
							 edgeRgb, edgeWidth);
					}
				}
				// Vertical edges at the corners of the polyline.
				if (!plan()) {
					const float z0 = elevation + std::max(wall.base, 0.0f);
					const float z1 = elevation + wall.base + wall.height;
					for (int i = 0; i < line.count; ++i) {
						if (!line.startJoint(i) || z1 <= z0) {
							continue;
						}
						for (const float d: { section.dl, section.dr }) {
							const glm::vec2 p = line.point(i, d, 0.0f);
							edge(builder, at(p, z0), at(p, z1), edgeRgb,
								 edgeWidth);
						}
					}
				}
			}

			// -- openings ---------------------------------------------------

			void buildOpening(const Opening &o, const Wall &wall)
			{
				if (o.kind == "void") {
					return;
				}
				const Polyline line(wall.points, wall.closed);
				if (o.segment < 0 || o.segment >= line.count) {
					return;
				}
				const WallSection section = sectionOf(_model, wall);
				const float elevation	  = _model.elevation(wall.level);
				std::vector<Bay> bays	  = baysOf(_model, wall, line, o.segment);
				const Bay *found		  = nullptr;
				for (const Bay &bay: bays) {
					if (bay.opening == &o) {
						found = &bay;
					}
				}
				if (found == nullptr) {
					return;
				}
				const Bay bay = *found;
				const int i	  = o.segment;
				const auto k  = static_cast<std::size_t>(i);
				auto quadOf	  = [&](float s0, float s1, float d0, float d1) {
					  return std::array<glm::vec2, 4> {
						  line.a[k] + line.u[k] * s0 + line.n[k] * d0,
						  line.a[k] + line.u[k] * s1 + line.n[k] * d0,
						  line.a[k] + line.u[k] * s1 + line.n[k] * d1,
						  line.a[k] + line.u[k] * s0 + line.n[k] * d1
					  };
				};
				auto planAt = [&](float s, float d) {
					return line.a[k] + line.u[k] * s + line.n[k] * d;
				};
				const float z0 = elevation + bay.v0;
				const float z1 = elevation + bay.v1;
				const Finish frame = finishOf(_model, o.frame);
				const Finish leaf  = finishOf(_model, o.leaf);
				const Finish glass = finishOf(_model, "vitrage");

				if (plan()) {
					buildOpeningSymbol(o, wall, section, bay, line, elevation);
					return;
				}
				Part &part = newPart(o.id, wall.level, PartLayer::Joinery);
				MeshBuilder builder(part.mesh);
				style(builder, o.id, o.status);
				const std::uint32_t edgeRgb = edgeColour(o.id, o.status);

				if (o.swings()) {
					const float sigma = o.swing == "left" ? 1.0f : -1.0f;
					const float dS	  = sigma > 0 ? section.dl : section.dr;
					const float dIn	  = dS - sigma * 0.07f;
					const float fa = std::min(dS, dIn), fb = std::max(dS, dIn);
					builder.look = frame.look;
					builder.prism(quadOf(bay.s0, bay.s0 + 0.045f, fa, fb), z0,
								  z1, frame.rgb);
					builder.prism(quadOf(bay.s1 - 0.045f, bay.s1, fa, fb), z0,
								  z1, frame.rgb);
					builder.prism(quadOf(bay.s0, bay.s1, fa, fb), z1 - 0.045f,
								  z1, frame.rgb);
					edge(builder, at(planAt(bay.s0, dS), z0),
						 at(planAt(bay.s0, dS), z1), edgeRgb, _options.edge * 0.6f);
					edge(builder, at(planAt(bay.s1, dS), z0),
						 at(planAt(bay.s1, dS), z1), edgeRgb, _options.edge * 0.6f);
					edge(builder, at(planAt(bay.s0, dS), z1),
						 at(planAt(bay.s1, dS), z1), edgeRgb, _options.edge * 0.6f);

					// The leaf, a part of its own that turns on its hinges.
					const bool atStart = o.hinge != "end";
					const float l0	   = bay.s0 + 0.035f;
					const float l1	   = bay.s1 - 0.035f;
					const float hingeS = atStart ? l0 : l1;
					const float la = std::min(dS - sigma * 0.045f, dS - sigma * 0.005f);
					const float lb = std::max(dS - sigma * 0.045f, dS - sigma * 0.005f);
					Part &leafPart = newPart(o.id, wall.level, PartLayer::Leaf);
					MeshBuilder leafBuilder(leafPart.mesh);
					style(leafBuilder, o.id, o.status);
					leafBuilder.look = leaf.look;
					const float top	 = z0 + std::min(bay.v1 - bay.v0 - 0.03f, 2.2f);
					leafBuilder.prism(quadOf(l0, l1, la, lb), z0 + 0.008f, top,
									  leaf.rgb);
					// Handle on both faces, opposite the hinges.
					const float handleS = atStart ? l1 - 0.07f : l0 + 0.07f;
					const float hz		= z0 + 1.05f;
					leafBuilder.look	= Look::Metal;
					for (const float side: { la - 0.05f, lb + 0.01f }) {
						leafBuilder.prism(
							quadOf(std::min(handleS, handleS - (atStart ? 0.13f : -0.13f)),
								   std::max(handleS, handleS - (atStart ? 0.13f : -0.13f)),
								   side, side + 0.04f),
							hz - 0.012f, hz + 0.012f, 0xb8bcbf);
					}
					edge(leafBuilder, at(planAt(l0, dS - sigma * 0.005f), top),
						 at(planAt(l1, dS - sigma * 0.005f), top), edgeRgb,
						 _options.edge * 0.5f);
					const glm::vec2 pivot = planAt(hingeS, dS - sigma * 0.005f);
					leafPart.pivot		  = at(pivot, z0);
					const glm::vec2 along = line.u[k] * (atStart ? 1.0f : -1.0f);
					const glm::vec2 open  = line.n[k] * sigma;
					const glm::vec3 U	  = worldNormal(along);
					const glm::vec3 N	  = worldNormal(open);
					leafPart.swingSign = (U.z * N.x - U.x * N.z) >= 0.0f ? 1.0f : -1.0f;
					return;
				}

				if (o.kind == "garage") {
					const float fi = section.fe - section.e * section.thickness;
					const float p0 = fi + section.e * 0.03f;
					const float p1 = fi + section.e * 0.07f;
					builder.look = frame.look;
					const float fa = std::min(p0, p1) - 0.03f;
					const float fb = std::max(p0, p1) + 0.03f;
					builder.prism(quadOf(bay.s0, bay.s0 + 0.08f, fa, fb), z0, z1, frame.rgb);
					builder.prism(quadOf(bay.s1 - 0.08f, bay.s1, fa, fb), z0, z1, frame.rgb);
					builder.prism(quadOf(bay.s0, bay.s1, fa, fb), z1 - 0.12f, z1, frame.rgb);
					builder.look	   = leaf.look;
					const float height = (z1 - 0.12f) - z0;
					for (int band = 0; band < 4; ++band) {
						const float b0 = z0 + height * static_cast<float>(band) / 4.0f;
						const float b1 = z0 + height * static_cast<float>(band + 1) / 4.0f - 0.012f;
						builder.prism(quadOf(bay.s0 + 0.08f, bay.s1 - 0.08f,
											 std::min(p0, p1), std::max(p0, p1)),
									  b0, b1, shade(leaf.rgb, band % 2 ? 0.96f : 1.0f));
					}
					return;
				}

				// Windows, french windows and sliding bays.
				const float dc = section.fe - section.e * section.thickness / 3.0f;
				const float fa = dc - 0.035f, fb = dc + 0.035f;
				builder.look   = frame.look;
				builder.prism(quadOf(bay.s0, bay.s0 + 0.06f, fa, fb), z0, z1, frame.rgb);
				builder.prism(quadOf(bay.s1 - 0.06f, bay.s1, fa, fb), z0, z1, frame.rgb);
				builder.prism(quadOf(bay.s0, bay.s1, fa, fb), z1 - 0.06f, z1, frame.rgb);
				builder.prism(quadOf(bay.s0, bay.s1, fa, fb), z0, z0 + 0.06f, frame.rgb);
				// A window has 1 to 8 leaves; a bigger count from a file is clamped.
				const int leaves  = std::clamp(o.leaves, 1, 8);
				const float in0	  = bay.s0 + 0.06f;
				const float in1	  = bay.s1 - 0.06f;
				const float width = (in1 - in0) / static_cast<float>(leaves);
				const bool sliding = o.kind == "sliding";
				for (int leafIndex = 0; leafIndex < leaves; ++leafIndex) {
					float s0 = in0 + width * static_cast<float>(leafIndex);
					float s1 = s0 + width;
					float depth = dc;
					if (sliding) {
						depth = dc + (leafIndex % 2 ? 0.022f : -0.022f);
						s0 -= leafIndex > 0 ? 0.03f : 0.0f;
						s1 += leafIndex + 1 < leaves ? 0.03f : 0.0f;
					}
					const float la = depth - 0.028f, lb = depth + 0.028f;
					const float lz0 = z0 + 0.06f, lz1 = z1 - 0.06f;
					builder.look	= frame.look;
					builder.prism(quadOf(s0, s0 + 0.05f, la, lb), lz0, lz1, frame.rgb);
					builder.prism(quadOf(s1 - 0.05f, s1, la, lb), lz0, lz1, frame.rgb);
					builder.prism(quadOf(s0, s1, la, lb), lz1 - 0.05f, lz1, frame.rgb);
					builder.prism(quadOf(s0, s1, la, lb), lz0, lz0 + 0.05f, frame.rgb);
					// Glazing, seen from both sides.
					builder.look = Look::Glass;
					const glm::vec2 g0 = planAt(s0 + 0.05f, depth);
					const glm::vec2 g1 = planAt(s1 - 0.05f, depth);
					const glm::vec3 nW = worldNormal(line.n[k]);
					for (const float side: { 1.0f, -1.0f }) {
						builder.quad(at(g0, lz0 + 0.05f), at(g1, lz0 + 0.05f),
									 at(g1, lz1 - 0.05f), at(g0, lz1 - 0.05f),
									 nW * side, glass.rgb);
					}
				}
				// Sill outside, board inside, for a window above the floor.
				if (bay.v0 > wall.base + 0.05f && o.kind == "window") {
					const Finish concrete = finishOf(_model, "beton");
					builder.look		  = Look::Concrete;
					const float out		  = section.fe + section.e * 0.04f;
					const float frameOut  = dc + section.e * 0.035f;
					builder.prism(quadOf(bay.s0 - 0.03f, bay.s1 + 0.03f,
										 std::min(out, frameOut), std::max(out, frameOut)),
								  z0 - 0.005f, z0 + 0.03f,
								  concrete.look == Look::Plain ? 0xa9a8a2 : concrete.rgb);
					const float fi		= section.fe - section.e * section.thickness;
					const float inside	= fi - section.e * 0.025f;
					const float frameIn = dc - section.e * 0.035f;
					builder.look		= Look::Wood;
					builder.prism(quadOf(bay.s0 - 0.02f, bay.s1 + 0.02f,
										 std::min(inside, frameIn), std::max(inside, frameIn)),
								  z0 - 0.002f, z0 + 0.02f, 0xc9a273);
				}
			}

			/// Plan symbols: the door swing on the floor, window lines.
			void buildOpeningSymbol(const Opening &o, const Wall &wall,
									const WallSection &section, const Bay &bay,
									const Polyline &line, float elevation)
			{
				Part &part = newPart(o.id, wall.level, PartLayer::Symbol);
				MeshBuilder builder(part.mesh);
				builder.look = Look::Unlit;
				const auto k = static_cast<std::size_t>(o.segment);
				auto planAt	 = [&](float s, float d) {
					 return line.a[k] + line.u[k] * s + line.n[k] * d;
				};
				const std::uint32_t ink = 0x3d4a4f;
				const float lineZ		= elevation + _options.cut + 0.02f;
				if (o.swings() || o.kind == "french_window") {
					const float sigma = o.swing == "left" ? 1.0f : -1.0f;
					const float dS	  = sigma > 0 ? section.dl : section.dr;
					const int count	  = o.swings() ? 1 : 2;
					const float width = (bay.s1 - bay.s0) / static_cast<float>(count);
					for (int leaf = 0; leaf < count; ++leaf) {
						const bool atStart = count == 2 ? leaf == 0 : o.hinge != "end";
						const glm::vec2 hinge = planAt(atStart ? bay.s0 : bay.s1, dS);
						const glm::vec2 closed =
							line.u[k] * (atStart ? 1.0f : -1.0f);
						const glm::vec2 open = line.n[k] * sigma;
						builder.ribbon(hinge, hinge + open * width, 0.035f, lineZ, ink);
						float from = std::atan2(closed.y, closed.x);
						float to   = std::atan2(open.y, open.x);
						while (to - from > Pi) {
							to -= 2.0f * Pi;
						}
						while (from - to > Pi) {
							to += 2.0f * Pi;
						}
						builder.arc(hinge, width, from, to, 0.018f, lineZ, 0x6f7b80);
					}
				}
				if (o.glazed()) {
					const float dc = section.fe - section.e * section.thickness / 3.0f;
					builder.ribbon(planAt(bay.s0, dc), planAt(bay.s1, dc), 0.05f,
								   lineZ + 0.002f, Lagon);
				}
				if (o.glazed() || o.kind == "garage") {
					for (const float d: { section.dl, section.dr }) {
						builder.ribbon(planAt(bay.s0, d), planAt(bay.s1, d), 0.02f,
									   lineZ, ink);
					}
				}
				for (const float s: { bay.s0, bay.s1 }) {
					builder.ribbon(planAt(s, section.dl), planAt(s, section.dr), 0.02f,
								   lineZ, ink);
				}
				if (o.kind == "garage") {
					const float mid = (section.dl + section.dr) * 0.5f;
					builder.ribbon(planAt(bay.s0, mid), planAt(bay.s1, mid), 0.06f,
								   lineZ + 0.002f, Safran);
				}
			}

			// -- slabs, rooms, frame ---------------------------------------

			void buildSlab(const Slab &slab)
			{
				const float top	   = _model.elevation(slab.level) + slab.top;
				const Finish f	   = finishOf(_model, slab.material);
				Part &part		   = newPart(slab.id, slab.level, PartLayer::Slab);
				MeshBuilder builder(part.mesh);
				style(builder, slab.id, slab.status);
				builder.look = plan() ? Look::Plain : f.look;
				builder.slab(slab.outline, top, slab.thickness,
							 plan() ? 0xf5efe4 : f.rgb);
				if (plan()) {
					return;
				}
				const std::uint32_t edgeRgb = edgeColour(slab.id, slab.status);
				for (std::size_t i = 0; i < slab.outline.size(); ++i) {
					const glm::vec2 a = slab.outline[i];
					const glm::vec2 b = slab.outline[(i + 1) % slab.outline.size()];
					edge(builder, at(a, top), at(b, top), edgeRgb, edgeSize(slab.id));
				}
			}

			void buildRoom(const Room &room)
			{
				const Finish f = finishOf(_model, room.floor);
				if (room.outline.size() < 3 || _model.material(room.floor) == nullptr) {
					return;
				}
				Part &part = newPart(room.id, room.level, PartLayer::Slab);
				MeshBuilder builder(part.mesh);
				builder.look = plan() ? Look::Plain : f.look;
				builder.polygon(room.outline, _model.elevation(room.level) + 0.012f,
								true, plan() ? 0xf3ece0 : f.rgb);
			}

			void buildColumn(const Column &c)
			{
				const float elevation = _model.elevation(c.level);
				float z0 = elevation + c.base;
				float z1 = z0 + c.height;
				if (plan()) {
					if (c.base + c.height <= 0.0f) {
						return;
					}
					z1 = std::min(z1, elevation + _options.cut);
				}
				const Finish f = finishOf(_model, c.material);
				Part &part	   = newPart(c.id, c.level, PartLayer::Frame);
				MeshBuilder builder(part.mesh);
				style(builder, c.id, c.status);
				builder.look   = plan() ? Look::Unlit : f.look;
				const float hw = c.width * 0.5f, hd = c.depth * 0.5f;
				const glm::vec2 p = c.position;
				auto rect = [&](float x0, float y0, float x1, float y1) {
					return std::array<glm::vec2, 4> {
						p + glm::vec2(x0, y0), p + glm::vec2(x1, y0),
						p + glm::vec2(x1, y1), p + glm::vec2(x0, y1)
					};
				};
				const std::uint32_t rgb = plan() ? Basalte : f.rgb;
				if (f.look == Look::Steel && !plan()) {
					// An H section: two flanges and a web.
					const float tf = 0.022f, tw = 0.013f;
					builder.prism(rect(-hw, -hd, hw, -hd + tf), z0, z1, rgb);
					builder.prism(rect(-hw, hd - tf, hw, hd), z0, z1, rgb);
					builder.prism(rect(-tw, -hd + tf, tw, hd - tf), z0, z1,
								  shade(rgb, 0.92f));
					builder.prism(rect(-hw - 0.05f, -hd - 0.05f, hw + 0.05f, hd + 0.05f),
								  z0, z0 + 0.02f, shade(rgb, 0.9f));
				} else {
					builder.prism(rect(-hw, -hd, hw, hd), z0, z1, rgb);
				}
				if (plan()) {
					return;
				}
				const std::uint32_t edgeRgb = edgeColour(c.id, c.status);
				const float size			= edgeSize(c.id) * 0.7f;
				const std::array<glm::vec2, 4> corners = rect(-hw, -hd, hw, hd);
				for (std::size_t i = 0; i < 4; ++i) {
					edge(builder, at(corners[i], z1), at(corners[(i + 1) % 4], z1),
						 edgeRgb, size);
					if (f.look != Look::Steel) {
						edge(builder, at(corners[i], z0), at(corners[i], z1), edgeRgb,
							 size);
					}
				}
			}

			void buildBeam(const Beam &beam)
			{
				const float top	  = _model.elevation(beam.level) + beam.top;
				const float bot	  = top - beam.depth;
				const glm::vec2 d = beam.b - beam.a;
				if (glm::length(d) < 1e-4f) {
					return;
				}
				const glm::vec2 u  = glm::normalize(d);
				const glm::vec2 n  = glm::vec2(-u.y, u.x);
				const Finish f	   = finishOf(_model, beam.material);
				Part &part		   = newPart(beam.id, beam.level, PartLayer::Frame);
				MeshBuilder builder(part.mesh);
				style(builder, beam.id, beam.status);
				builder.look   = f.look;
				const float hw = beam.width * 0.5f;
				auto band	   = [&](float w) {
					   return std::array<glm::vec2, 4> { beam.a - n * w, beam.b - n * w,
														 beam.b + n * w, beam.a + n * w };
				};
				if (f.look == Look::Steel) {
					const float tf = 0.018f;
					builder.prism(band(hw), top - tf, top, f.rgb);
					builder.prism(band(hw), bot, bot + tf, f.rgb);
					builder.prism(band(0.0075f), bot + tf, top - tf, shade(f.rgb, 0.92f));
				} else {
					builder.prism(band(hw), bot, top, f.rgb);
				}
				const std::uint32_t edgeRgb = edgeColour(beam.id, beam.status);
				const float size			= edgeSize(beam.id) * 0.7f;
				for (const float side: { -hw, hw }) {
					edge(builder, at(beam.a + n * side, top), at(beam.b + n * side, top),
						 edgeRgb, size);
					edge(builder, at(beam.a + n * side, bot), at(beam.b + n * side, bot),
						 edgeRgb, size);
				}
			}

			// -- roofs ------------------------------------------------------

			void buildRoof(const Roof &roof)
			{
				const Wall *wall = _model.wall(roof.wall);
				if (wall == nullptr || wall->points.size() < 3) {
					return;
				}
				if (roof.kind == "flat") {
					buildFlatRoof(roof, *wall);
					return;
				}
				glm::vec2 lo(std::numeric_limits<float>::max());
				glm::vec2 hi(-std::numeric_limits<float>::max());
				for (const glm::vec2 &p: wall->points) {
					lo = glm::min(lo, p);
					hi = glm::max(hi, p);
				}
				const bool alongX = roof.ridge != "y";
				// a: along the ridge, c: across.
				const float a0 = alongX ? lo.x : lo.y, a1 = alongX ? hi.x : hi.y;
				const float c0 = alongX ? lo.y : lo.x, c1 = alongX ? hi.y : hi.x;
				auto planOf	   = [alongX](float a, float c) {
					   return alongX ? glm::vec2(a, c) : glm::vec2(c, a);
				};
				const float eave  = _model.elevation(roof.level) + roof.eave;
				const float slope = roof.pitch / 100.0f;
				const float half  = (c1 - c0) * 0.5f;
				const float cm	  = (c0 + c1) * 0.5f;
				const float ridge = eave + slope * half;
				const float ov	  = roof.overhang;
				const float tv	  = roof.thickness * std::sqrt(1.0f + slope * slope);
				auto under		  = [&](float c) {
					   return eave + slope * (half - std::abs(c - cm));
				};
				const Finish cover = finishOf(_model, roof.material);
				Part &part		   = newPart(roof.id, roof.level, PartLayer::Roof);
				MeshBuilder builder(part.mesh);
				style(builder, roof.id, roof.status);
				const std::uint32_t edgeRgb = edgeColour(roof.id, roof.status);
				const float edgeWidth		= edgeSize(roof.id);
				const float A0 = a0 - ov, A1 = a1 + ov;
				const std::uint32_t soffit =
					cover.look == Look::Cladding ? shade(cover.rgb, 0.9f) : 0xc8a77e;
				for (const float side: { -1.0f, 1.0f }) {
					const float ce = side < 0 ? c0 - ov : c1 + ov;
					const float ue = under(ce), te = ue + tv;
					const float um = under(cm), tm = um + tv;
					// Upward normal of this slope.
					const glm::vec2 acrossPlan = planOf(0.0f, side);
					glm::vec3 up = glm::normalize(
						glm::vec3(0.0f, 1.0f, 0.0f) + worldNormal(acrossPlan) * slope);
					builder.look = cover.look;
					builder.quad(at(planOf(A0, ce), te), at(planOf(A1, ce), te),
								 at(planOf(A1, cm), tm), at(planOf(A0, cm), tm), up,
								 cover.rgb);
					builder.look = cover.look == Look::Cladding ? Look::Cladding
																: Look::Wood;
					builder.quad(at(planOf(A0, ce), ue), at(planOf(A1, ce), ue),
								 at(planOf(A1, cm), um), at(planOf(A0, cm), um), -up,
								 soffit);
					// Fascia along the eave, verges at both ends.
					builder.look = Look::Plain;
					builder.quad(at(planOf(A0, ce), ue), at(planOf(A1, ce), ue),
								 at(planOf(A1, ce), te), at(planOf(A0, ce), te),
								 worldNormal(acrossPlan), 0xf1eee8);
					for (const float end: { -1.0f, 1.0f }) {
						const float a = end < 0 ? A0 : A1;
						builder.quad(at(planOf(a, ce), ue), at(planOf(a, cm), um),
									 at(planOf(a, cm), tm), at(planOf(a, ce), te),
									 worldNormal(planOf(end, 0.0f)), 0xf1eee8);
						edge(builder, at(planOf(a, ce), te), at(planOf(a, cm), tm),
							 edgeRgb, edgeWidth);
					}
					edge(builder, at(planOf(A0, ce), te), at(planOf(A1, ce), te),
						 edgeRgb, edgeWidth);
					edge(builder, at(planOf(A0, ce), ue), at(planOf(A1, ce), ue),
						 edgeRgb, edgeWidth * 0.7f);
				}
				// Ridge capping.
				builder.look = cover.look;
				const float tm = under(cm) + tv;
				builder.bar(at(planOf(A0, cm), tm + 0.02f), at(planOf(A1, cm), tm + 0.02f),
							0.12f, shade(cover.rgb, 0.85f));
				edge(builder, at(planOf(A0, cm), tm + 0.07f), at(planOf(A1, cm), tm + 0.07f),
					 edgeRgb, edgeWidth);

				// Gables: masonry triangles at both ends, in the outer finish
				// of the wall under them.
				const WallSection section = sectionOf(_model, *wall);
				const Finish outer		  = section.finish.front();
				const float tw			  = section.thickness;
				const float elevation	  = _model.elevation(roof.level);
				(void)elevation;
				Part &gables = newPart(roof.id, roof.level, PartLayer::Roof);
				MeshBuilder gable(gables.mesh);
				style(gable, roof.id, roof.status);
				gable.look = outer.look;
				for (const float end: { -1.0f, 1.0f }) {
					const float outside = end < 0 ? a0 : a1;
					const float inside	= outside - end * tw;
					const glm::vec3 out = worldNormal(planOf(end, 0.0f));
					for (const float a: { outside, inside }) {
						const glm::vec3 normal = a == outside ? out : -out;
						const Finish &f = a == outside ? outer : section.finish.back();
						gable.look		= f.look;
						gable.triangle(at(planOf(a, c0), eave), at(planOf(a, c1), eave),
									   at(planOf(a, cm), ridge), normal, f.rgb, f.rgb,
									   shade(f.rgb, 0.95f));
					}
					for (const float side: { -1.0f, 1.0f }) {
						const float ce = side < 0 ? c0 : c1;
						glm::vec3 up   = glm::normalize(glm::vec3(0, 1, 0)
														+ worldNormal(planOf(0.0f, side)) * slope);
						gable.look	   = outer.look;
						gable.quad(at(planOf(outside, ce), eave), at(planOf(inside, ce), eave),
								   at(planOf(inside, cm), ridge), at(planOf(outside, cm), ridge),
								   up, outer.rgb);
					}
					edge(gable, at(planOf(outside, c0), eave), at(planOf(outside, c1), eave),
						 edgeRgb, edgeWidth * 0.7f);
				}
			}

			void buildFlatRoof(const Roof &roof, const Wall &wall)
			{
				const float eave = _model.elevation(roof.level) + roof.eave;
				const Finish cover = finishOf(_model, roof.material);
				Part &part		   = newPart(roof.id, roof.level, PartLayer::Roof);
				MeshBuilder builder(part.mesh);
				style(builder, roof.id, roof.status);
				builder.look = cover.look;
				builder.slab(wall.points, eave + roof.thickness, roof.thickness,
							 cover.rgb);
				// Parapet (acrotère) on the outline, in the outer finish.
				const WallSection section = sectionOf(_model, wall);
				const Finish outer		  = section.finish.front();
				const Polyline line(wall.points, true);
				const float z0 = eave + roof.thickness;
				const float z1 = eave + roof.thickness + 0.55f;
				const float in = 0.2f * (signedArea(wall.points) >= 0.0f ? 1.0f : -1.0f);
				const std::uint32_t edgeRgb = edgeColour(roof.id, roof.status);
				for (int i = 0; i < line.count; ++i) {
					const auto k = static_cast<std::size_t>(i);
					const float l = line.length[k];
					const std::array<glm::vec2, 4> q { line.point(i, 0.0f, 0.0f),
													   line.point(i, 0.0f, l),
													   line.point(i, in, l),
													   line.point(i, in, 0.0f) };
					builder.look = outer.look;
					builder.prism(q, eave, z1, outer.rgb, false);
					edge(builder, at(q[0], z1), at(q[1], z1), edgeRgb, edgeSize(roof.id));
					edge(builder, at(q[3], z1), at(q[2], z1), edgeRgb, edgeSize(roof.id));
					edge(builder, at(q[3], z0), at(q[2], z0), edgeRgb, edgeSize(roof.id) * 0.6f);
				}
			}
		};
	}	 // namespace

	std::vector<Part> build(const Model &model, const BuildOptions &options)
	{
		Builder builder(model, options);
		builder.run();
		return std::move(builder.parts);
	}

	std::vector<Segment2D> collisionSegments(const Model &model,
											 const std::string &level)
	{
		std::vector<Segment2D> segments;
		auto addQuad = [&segments](const std::array<glm::vec2, 4> &q) {
			for (std::size_t i = 0; i < 4; ++i) {
				segments.push_back({ q[i], q[(i + 1) % 4] });
			}
		};
		for (const Wall &wall: model.walls) {
			if (wall.level != level) {
				continue;
			}
			const Polyline line(wall.points, wall.closed);
			const WallSection section = sectionOf(model, wall);
			for (const Piece &piece: piecesOf(model, wall, line, 0.0f)) {
				if (piece.z0 > 1.5f || piece.z1 < 0.3f) {
					continue;
				}
				const int i = piece.segment;
				addQuad({ line.point(i, section.dl, piece.s0),
						  line.point(i, section.dl, piece.s1),
						  line.point(i, section.dr, piece.s1),
						  line.point(i, section.dr, piece.s0) });
			}
			// Glazing down to the floor stops a person too.
			for (int i = 0; i < line.count; ++i) {
				for (const Bay &bay: baysOf(model, wall, line, i)) {
					if (bay.opening->glazed() && bay.v0 < 0.3f) {
						const float mid = (section.dl + section.dr) * 0.5f;
						segments.push_back({ line.point(i, mid, bay.s0),
											 line.point(i, mid, bay.s1) });
					}
				}
			}
		}
		for (const Column &c: model.columns) {
			if (c.level != level || c.base > 1.5f || c.base + c.height < 0.3f) {
				continue;
			}
			const glm::vec2 h(c.width * 0.5f, c.depth * 0.5f);
			addQuad({ c.position + glm::vec2(-h.x, -h.y),
					  c.position + glm::vec2(h.x, -h.y),
					  c.position + glm::vec2(h.x, h.y),
					  c.position + glm::vec2(-h.x, h.y) });
		}
		return segments;
	}

	void footprint(const Model &model, glm::vec2 &lo, glm::vec2 &hi)
	{
		lo = glm::vec2(std::numeric_limits<float>::max());
		hi = glm::vec2(-std::numeric_limits<float>::max());
		for (const Wall &wall: model.walls) {
			for (const glm::vec2 &p: wall.points) {
				lo = glm::min(lo, p);
				hi = glm::max(hi, p);
			}
		}
		for (const Slab &slab: model.slabs) {
			for (const glm::vec2 &p: slab.outline) {
				lo = glm::min(lo, p);
				hi = glm::max(hi, p);
			}
		}
		if (lo.x > hi.x) {
			lo = glm::vec2(0.0f);
			hi = glm::vec2(10.0f);
		}
	}

	float topOf(const Model &model)
	{
		float top = 3.0f;
		for (const Wall &wall: model.walls) {
			top = std::max(top, model.elevation(wall.level) + wall.base + wall.height);
		}
		for (const Roof &roof: model.roofs) {
			const Wall *wall = model.wall(roof.wall);
			float span		 = 0.0f;
			if (wall != nullptr && roof.kind == "gable") {
				glm::vec2 lo(1e9f), hi(-1e9f);
				for (const glm::vec2 &p: wall->points) {
					lo = glm::min(lo, p);
					hi = glm::max(hi, p);
				}
				span = roof.ridge == "y" ? hi.x - lo.x : hi.y - lo.y;
			}
			top = std::max(top, model.elevation(roof.level) + roof.eave
									+ roof.pitch / 100.0f * span * 0.5f + roof.thickness);
		}
		return top;
	}

	Mesh groundMesh(glm::vec2 lo, glm::vec2 hi, float altitude)
	{
		Mesh mesh;
		MeshBuilder builder(mesh);
		builder.look		  = Look::Grass;
		const glm::vec2 inLo  = lo - glm::vec2(0.05f);
		const glm::vec2 inHi  = hi + glm::vec2(0.05f);
		const glm::vec2 outLo = lo - glm::vec2(1.5f);
		const glm::vec2 outHi = hi + glm::vec2(1.5f);
		const std::uint32_t dark = shade(Grass, 0.55f);
		// Under the building, then the contact shadow around it.
		builder.quad(at(inLo, altitude), at({ inHi.x, inLo.y }, altitude),
					 at(inHi, altitude), at({ inLo.x, inHi.y }, altitude),
					 { 0, 1, 0 }, dark);
		const glm::vec2 inner[4] = { inLo, { inHi.x, inLo.y }, inHi, { inLo.x, inHi.y } };
		const glm::vec2 outer[4] = { outLo, { outHi.x, outLo.y }, outHi, { outLo.x, outHi.y } };
		for (int i = 0; i < 4; ++i) {
			const int j = (i + 1) % 4;
			builder.quad(at(inner[i], altitude), at(inner[j], altitude),
						 at(outer[j], altitude), at(outer[i], altitude), { 0, 1, 0 },
						 dark, dark, Grass, Grass);
		}
		// A round presentation plinth: grass from the shadow to its edge,
		// then a sand-coloured side 40 cm high.
		const glm::vec2 centre = (lo + hi) * 0.5f;
		const int segments	   = 64;
		const float plinth	   = 0.5f * glm::length(outHi - outLo) + 2.0f;
		auto onRect			   = [&](glm::vec2 dir) {
			   const glm::vec2 half = (outHi - outLo) * 0.5f;
			   const float tx = std::abs(dir.x) > 1e-6f ? half.x / std::abs(dir.x) : 1e9f;
			   const float ty = std::abs(dir.y) > 1e-6f ? half.y / std::abs(dir.y) : 1e9f;
			   return centre + dir * std::min(tx, ty);
		};
		for (int i = 0; i < segments; ++i) {
			const float a0 = 2.0f * Pi * static_cast<float>(i) / segments;
			const float a1 = 2.0f * Pi * static_cast<float>(i + 1) / segments;
			const glm::vec2 d0(std::cos(a0), std::sin(a0));
			const glm::vec2 d1(std::cos(a1), std::sin(a1));
			// The rectangle's corners must be on the ring too.
			builder.look = Look::Grass;
			const glm::vec2 r0 = onRect(d0), r1 = onRect(d1);
			builder.quad(at(r0, altitude), at(r1, altitude),
						 at(centre + d1 * plinth, altitude),
						 at(centre + d0 * plinth, altitude), { 0, 1, 0 }, Grass, Grass,
						 shade(Grass, 1.04f), shade(Grass, 1.04f));
			builder.look		 = Look::Plain;
			const glm::vec2 out0 = centre + d0 * plinth;
			const glm::vec2 out1 = centre + d1 * plinth;
			const glm::vec2 mid	 = (d0 + d1) * 0.5f;
			builder.quad(at(out0, altitude - 0.4f), at(out1, altitude - 0.4f),
						 at(out1, altitude), at(out0, altitude),
						 { mid.x, 0.0f, -mid.y }, shade(SableSol, 0.9f));
			builder.quad(at(out0, altitude), at(out1, altitude),
						 at(centre + d1 * (plinth + 0.06f), altitude),
						 at(centre + d0 * (plinth + 0.06f), altitude), { 0, 1, 0 },
						 SableSol);
		}
		// Fill the four corner gaps between the rectangle and the ring of
		// rectangle points: the ring above passes through the corners only
		// approximately, so add the rectangle's corner triangles.
		for (int i = 0; i < 4; ++i) {
			const glm::vec2 corner = outer[i];
			const glm::vec2 dir	   = glm::normalize(corner - centre);
			const float angle	   = std::atan2(dir.y, dir.x);
			const float step	   = 2.0f * Pi / segments;
			const float before	   = std::floor(angle / step) * step;
			const glm::vec2 p0 = onRect({ std::cos(before), std::sin(before) });
			const glm::vec2 p1 = onRect({ std::cos(before + step), std::sin(before + step) });
			builder.look	   = Look::Grass;
			builder.triangle(at(p0, altitude), at(corner, altitude), at(p1, altitude),
							 { 0, 1, 0 }, Grass, Grass, Grass);
		}
		return mesh;
	}

	Mesh skyMesh(float radius)
	{
		Mesh mesh;
		MeshBuilder builder(mesh);
		builder.look = Look::Unlit;
		// Elevation bands, in degrees, and their colours.
		const float bands[] = { -90.0f, -8.0f, 0.0f, 12.0f, 35.0f, 90.0f };
		const std::uint32_t colours[] = { SableSol, SableSol, LagonPale,
										  mix(LagonPale, LagonClair, 0.35f),
										  mix(LagonPale, LagonClair, 0.75f), LagonClair };
		const int segments = 48;
		for (std::size_t b = 0; b + 1 < std::size(bands); ++b) {
			const float e0 = glm::radians(bands[b]);
			const float e1 = glm::radians(bands[b + 1]);
			for (int i = 0; i < segments; ++i) {
				const float a0 = 2.0f * Pi * static_cast<float>(i) / segments;
				const float a1 = 2.0f * Pi * static_cast<float>(i + 1) / segments;
				auto p		   = [radius](float a, float e) {
					  return glm::vec3(std::cos(e) * std::cos(a), std::sin(e),
									   std::cos(e) * std::sin(a))
						  * radius;
				};
				const glm::vec3 q0 = p(a0, e0), q1 = p(a1, e0), q2 = p(a1, e1),
								q3 = p(a0, e1);
				const glm::vec3 inward = -glm::normalize(q0 + q1 + q2 + q3);
				builder.quad(q0, q1, q2, q3, inward, colours[b], colours[b],
							 colours[b + 1], colours[b + 1]);
			}
		}
		return mesh;
	}

}	 // namespace bim
