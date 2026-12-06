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

#include "bim/Mesh.hpp"

#include <algorithm>
#include <cmath>

namespace bim
{
	void Mesh::append(const Mesh &other)
	{
		const auto base = static_cast<std::uint32_t>(vertices.size());
		vertices.insert(vertices.end(), other.vertices.begin(),
						other.vertices.end());
		for (const std::uint32_t index: other.indices) {
			indices.push_back(base + index);
		}
	}

	double Mesh::volume(void) const
	{
		double total = 0.0;
		for (std::size_t i = 0; i + 2 < indices.size(); i += 3) {
			const glm::dvec3 a(vertices[indices[i]].position);
			const glm::dvec3 b(vertices[indices[i + 1]].position);
			const glm::dvec3 c(vertices[indices[i + 2]].position);
			total += glm::dot(a, glm::cross(b, c)) / 6.0;
		}
		return total;
	}

	std::uint32_t shade(std::uint32_t rgb, float factor)
	{
		std::uint32_t out = 0;
		for (int shift = 0; shift <= 16; shift += 8) {
			const float channel = static_cast<float>((rgb >> shift) & 0xffu);
			out |= static_cast<std::uint32_t>(
					   std::clamp(channel * factor, 0.0f, 255.0f))
				<< shift;
		}
		return out;
	}

	std::uint32_t mix(std::uint32_t a, std::uint32_t b, float t)
	{
		std::uint32_t out = 0;
		for (int shift = 0; shift <= 16; shift += 8) {
			const float ca = static_cast<float>((a >> shift) & 0xffu);
			const float cb = static_cast<float>((b >> shift) & 0xffu);
			out |= static_cast<std::uint32_t>(
					   std::clamp(ca + (cb - ca) * t, 0.0f, 255.0f))
				<< shift;
		}
		return out;
	}

	namespace
	{
		float cross2(glm::vec2 a, glm::vec2 b)
		{
			return a.x * b.y - a.y * b.x;
		}

		bool inside(glm::vec2 p, glm::vec2 a, glm::vec2 b, glm::vec2 c)
		{
			const float d1 = cross2(b - a, p - a);
			const float d2 = cross2(c - b, p - b);
			const float d3 = cross2(a - c, p - c);
			return d1 > 1e-7f && d2 > 1e-7f && d3 > 1e-7f;
		}

		glm::vec3 at(glm::vec2 plan, float altitude)
		{
			return toWorld(plan, altitude);
		}
	}	 // namespace

	std::vector<std::array<std::uint32_t, 3>>
		triangulate(const std::vector<glm::vec2> &polygon)
	{
		std::vector<std::array<std::uint32_t, 3>> triangles;
		std::vector<std::uint32_t> left;
		for (std::uint32_t i = 0; i < polygon.size(); ++i) {
			left.push_back(i);
		}
		if (signedArea(polygon) < 0.0f) {
			std::reverse(left.begin(), left.end());
		}
		std::size_t guard = 0;
		while (left.size() > 3 && guard < polygon.size() * polygon.size()) {
			++guard;
			bool clipped = false;
			for (std::size_t i = 0; i < left.size(); ++i) {
				const std::uint32_t ia = left[(i + left.size() - 1) % left.size()];
				const std::uint32_t ib = left[i];
				const std::uint32_t ic = left[(i + 1) % left.size()];
				const glm::vec2 a = polygon[ia], b = polygon[ib],
								c = polygon[ic];
				if (cross2(b - a, c - b) <= 1e-9f) {
					continue;	 // reflex or flat corner
				}
				bool ear = true;
				for (const std::uint32_t other: left) {
					if (other != ia && other != ib && other != ic
						&& inside(polygon[other], a, b, c)) {
						ear = false;
						break;
					}
				}
				if (ear) {
					triangles.push_back({ ia, ib, ic });
					left.erase(left.begin() + static_cast<std::ptrdiff_t>(i));
					clipped = true;
					break;
				}
			}
			if (!clipped) {
				// Degenerate outline: drop a collinear point and go on.
				left.erase(left.begin());
			}
		}
		if (left.size() == 3) {
			triangles.push_back({ left[0], left[1], left[2] });
		}
		return triangles;
	}

	MeshBuilder::MeshBuilder(Mesh &mesh)
		: _mesh(mesh)
	{
	}

	std::uint32_t MeshBuilder::colour(std::uint32_t rgb) const
	{
		return tintAmount > 0.0f ? mix(rgb, tint, tintAmount) : rgb;
	}

	void MeshBuilder::triangle(const glm::vec3 &a, const glm::vec3 &b,
							   const glm::vec3 &c, const glm::vec3 &normal,
							   std::uint32_t ca, std::uint32_t cb,
							   std::uint32_t cc)
	{
		const glm::vec2 flags(
			static_cast<float>(forcedLook >= 0 ? forcedLook
											   : static_cast<int>(look)),
			glow);
		const auto first = static_cast<std::uint32_t>(_mesh.vertices.size());
		_mesh.vertices.push_back({ a, normal, flags, colour(ca) });
		_mesh.vertices.push_back({ b, normal, flags, colour(cb) });
		_mesh.vertices.push_back({ c, normal, flags, colour(cc) });
		if (glm::dot(glm::cross(b - a, c - a), normal) >= 0.0f) {
			_mesh.indices.insert(_mesh.indices.end(),
								 { first, first + 1, first + 2 });
		} else {
			_mesh.indices.insert(_mesh.indices.end(),
								 { first, first + 2, first + 1 });
		}
	}

	void MeshBuilder::quad(const glm::vec3 &a, const glm::vec3 &b,
						   const glm::vec3 &c, const glm::vec3 &d,
						   const glm::vec3 &normal, std::uint32_t ca,
						   std::uint32_t cb, std::uint32_t cc, std::uint32_t cd)
	{
		const glm::vec2 flags(
			static_cast<float>(forcedLook >= 0 ? forcedLook
											   : static_cast<int>(look)),
			glow);
		const auto first = static_cast<std::uint32_t>(_mesh.vertices.size());
		_mesh.vertices.push_back({ a, normal, flags, colour(ca) });
		_mesh.vertices.push_back({ b, normal, flags, colour(cb) });
		_mesh.vertices.push_back({ c, normal, flags, colour(cc) });
		_mesh.vertices.push_back({ d, normal, flags, colour(cd) });
		// The diagonals give the orientation even when one edge is empty.
		if (glm::dot(glm::cross(c - a, d - b), normal) >= 0.0f) {
			_mesh.indices.insert(_mesh.indices.end(),
								 { first, first + 1, first + 2, first,
								   first + 2, first + 3 });
		} else {
			_mesh.indices.insert(_mesh.indices.end(),
								 { first, first + 2, first + 1, first,
								   first + 3, first + 2 });
		}
	}

	void MeshBuilder::quad(const glm::vec3 &a, const glm::vec3 &b,
						   const glm::vec3 &c, const glm::vec3 &d,
						   const glm::vec3 &normal, std::uint32_t rgb)
	{
		quad(a, b, c, d, normal, rgb, rgb, rgb, rgb);
	}

	void MeshBuilder::wallFace(glm::vec2 p0, glm::vec2 p1, float z0, float z1,
							   const glm::vec3 &normal, std::uint32_t rgb,
							   float floor, float ceiling)
	{
		if (z1 - z0 < 1e-5f || glm::length(p1 - p0) < 1e-5f) {
			return;
		}
		auto occlusion = [floor, ceiling](float z) {
			const float low	 = 0.72f
				+ 0.28f * std::clamp((z - floor) / 0.30f, 0.0f, 1.0f);
			const float high = 0.88f
				+ 0.12f * std::clamp((ceiling - z) / 0.20f, 0.0f, 1.0f);
			return std::min(low, high);
		};
		std::vector<float> cuts { z0 };
		for (const float z: { floor + 0.30f, ceiling - 0.20f }) {
			if (z > z0 + 1e-4f && z < z1 - 1e-4f) {
				cuts.push_back(z);
			}
		}
		cuts.push_back(z1);
		std::sort(cuts.begin(), cuts.end());
		for (std::size_t i = 0; i + 1 < cuts.size(); ++i) {
			const float lo = cuts[i], hi = cuts[i + 1];
			const std::uint32_t cl = shade(rgb, occlusion(lo));
			const std::uint32_t ch = shade(rgb, occlusion(hi));
			quad(at(p0, lo), at(p1, lo), at(p1, hi), at(p0, hi), normal, cl,
				 cl, ch, ch);
		}
	}

	void MeshBuilder::prism(const std::array<glm::vec2, 4> &plan, float z0,
							float z1, std::uint32_t rgb, bool bottom)
	{
		glm::vec2 centre(0.0f);
		for (const glm::vec2 &p: plan) {
			centre += p * 0.25f;
		}
		quad(at(plan[0], z1), at(plan[1], z1), at(plan[2], z1),
			 at(plan[3], z1), { 0, 1, 0 }, rgb);
		if (bottom) {
			quad(at(plan[0], z0), at(plan[1], z0), at(plan[2], z0),
				 at(plan[3], z0), { 0, -1, 0 }, shade(rgb, 0.85f));
		}
		for (std::size_t i = 0; i < 4; ++i) {
			const glm::vec2 a = plan[i], b = plan[(i + 1) % 4];
			const glm::vec2 edge = b - a;
			if (glm::length(edge) < 1e-6f) {
				continue;
			}
			glm::vec2 out(edge.y, -edge.x);
			if (glm::dot(out, (a + b) * 0.5f - centre) < 0.0f) {
				out = -out;
			}
			out = glm::normalize(out);
			quad(at(a, z0), at(b, z0), at(b, z1), at(a, z1),
				 { out.x, 0.0f, -out.y }, rgb);
		}
	}

	void MeshBuilder::box(const glm::vec3 &lo, const glm::vec3 &hi,
						  std::uint32_t rgb)
	{
		quad({ lo.x, hi.y, lo.z }, { lo.x, hi.y, hi.z }, { hi.x, hi.y, hi.z },
			 { hi.x, hi.y, lo.z }, { 0, 1, 0 }, rgb);
		quad({ lo.x, lo.y, lo.z }, { hi.x, lo.y, lo.z }, { hi.x, lo.y, hi.z },
			 { lo.x, lo.y, hi.z }, { 0, -1, 0 }, shade(rgb, 0.85f));
		quad({ lo.x, lo.y, hi.z }, { hi.x, lo.y, hi.z }, { hi.x, hi.y, hi.z },
			 { lo.x, hi.y, hi.z }, { 0, 0, 1 }, rgb);
		quad({ lo.x, lo.y, lo.z }, { hi.x, lo.y, lo.z }, { hi.x, hi.y, lo.z },
			 { lo.x, hi.y, lo.z }, { 0, 0, -1 }, rgb);
		quad({ hi.x, lo.y, lo.z }, { hi.x, lo.y, hi.z }, { hi.x, hi.y, hi.z },
			 { hi.x, hi.y, lo.z }, { 1, 0, 0 }, rgb);
		quad({ lo.x, lo.y, lo.z }, { lo.x, lo.y, hi.z }, { lo.x, hi.y, hi.z },
			 { lo.x, hi.y, lo.z }, { -1, 0, 0 }, rgb);
	}

	void MeshBuilder::bar(const glm::vec3 &a, const glm::vec3 &b, float size,
						  std::uint32_t rgb)
	{
		const glm::vec3 axis = b - a;
		const float length	 = glm::length(axis);
		if (length < 1e-6f) {
			return;
		}
		const glm::vec3 d = axis / length;
		const glm::vec3 helper =
			std::abs(d.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
		const glm::vec3 s = glm::normalize(glm::cross(d, helper)) * (size * 0.5f);
		const glm::vec3 t = glm::normalize(glm::cross(d, s)) * (size * 0.5f);
		const glm::vec3 corners[4] = { s + t, -s + t, -s - t, s - t };
		for (int i = 0; i < 4; ++i) {
			const glm::vec3 c0 = corners[i], c1 = corners[(i + 1) % 4];
			const glm::vec3 normal = glm::normalize(c0 + c1);
			quad(a + c0, a + c1, b + c1, b + c0, normal, rgb);
		}
		quad(a + corners[0], a + corners[1], a + corners[2], a + corners[3],
			 -d, rgb);
		quad(b + corners[0], b + corners[1], b + corners[2], b + corners[3],
			 d, rgb);
	}

	void MeshBuilder::ribbon(glm::vec2 a, glm::vec2 b, float width,
							 float altitude, std::uint32_t rgb)
	{
		const glm::vec2 edge = b - a;
		if (glm::length(edge) < 1e-6f) {
			return;
		}
		const glm::vec2 n =
			glm::normalize(glm::vec2(-edge.y, edge.x)) * (width * 0.5f);
		quad(at(a - n, altitude), at(b - n, altitude), at(b + n, altitude),
			 at(a + n, altitude), { 0, 1, 0 }, rgb);
	}

	void MeshBuilder::arc(glm::vec2 centre, float radius, float from,
						  float to, float width, float altitude,
						  std::uint32_t rgb, int segments)
	{
		const float inner = radius - width * 0.5f;
		const float outer = radius + width * 0.5f;
		for (int i = 0; i < segments; ++i) {
			const float a0 = from + (to - from) * static_cast<float>(i)
				/ static_cast<float>(segments);
			const float a1 = from + (to - from) * static_cast<float>(i + 1)
				/ static_cast<float>(segments);
			const glm::vec2 d0(std::cos(a0), std::sin(a0));
			const glm::vec2 d1(std::cos(a1), std::sin(a1));
			quad(at(centre + d0 * inner, altitude),
				 at(centre + d1 * inner, altitude),
				 at(centre + d1 * outer, altitude),
				 at(centre + d0 * outer, altitude), { 0, 1, 0 }, rgb);
		}
	}

	void MeshBuilder::polygon(const std::vector<glm::vec2> &outline,
							  float altitude, bool up, std::uint32_t rgb)
	{
		const glm::vec3 normal(0.0f, up ? 1.0f : -1.0f, 0.0f);
		for (const auto &t: triangulate(outline)) {
			triangle(at(outline[t[0]], altitude), at(outline[t[1]], altitude),
					 at(outline[t[2]], altitude), normal, rgb, rgb, rgb);
		}
	}

	void MeshBuilder::slab(const std::vector<glm::vec2> &outline, float top,
						   float thickness, std::uint32_t rgb)
	{
		const float bottom = top - thickness;
		polygon(outline, top, true, rgb);
		polygon(outline, bottom, false, shade(rgb, 0.9f));
		const float sign = signedArea(outline) >= 0.0f ? 1.0f : -1.0f;
		for (std::size_t i = 0; i < outline.size(); ++i) {
			const glm::vec2 a = outline[i];
			const glm::vec2 b = outline[(i + 1) % outline.size()];
			const glm::vec2 edge = b - a;
			if (glm::length(edge) < 1e-6f) {
				continue;
			}
			// Outward is on the right of a counter-clockwise outline.
			const glm::vec2 out =
				glm::normalize(glm::vec2(edge.y, -edge.x)) * sign;
			quad(at(a, bottom), at(b, bottom), at(b, top), at(a, top),
				 { out.x, 0.0f, -out.y }, shade(rgb, 0.92f));
		}
	}

}	 // namespace bim
