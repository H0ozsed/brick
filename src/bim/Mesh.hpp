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

#pragma once

/**
 * @file
 * @brief Triangle meshes of the building, without any engine type.
 *
 * Each vertex carries a colour and two flags: flags.x is the material look
 * (bim::Look) that glsl/mesh.frag draws procedurally from the position,
 * flags.y a glow. The hosts copy these meshes into engine objects.
 */

#include <array>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "bim/Model.hpp"

namespace bim
{
	/// A vertex in model space (metres).
	struct Vertex {
		glm::vec3 position { 0.0f };
		glm::vec3 normal { 0.0f, 1.0f, 0.0f };
		glm::vec2 flags { 0.0f };	 ///< x: material look, y: glow
		std::uint32_t rgb = 0;		 ///< 0xRRGGBB, sRGB
	};

	/// Indexed triangles.
	struct Mesh {
		std::vector<Vertex> vertices;
		std::vector<std::uint32_t> indices;

		/// Number of triangles.
		std::size_t triangleCount(void) const
		{
			return indices.size() / 3;
		}
		/// Add the triangles of another mesh.
		void append(const Mesh &other);
		/// Volume enclosed by the triangles (divergence theorem); exact for
		/// a closed mesh whose faces are wound outwards.
		double volume(void) const;
	};

	/// A colour multiplied by a factor, channel by channel.
	std::uint32_t shade(std::uint32_t rgb, float factor);
	/// Linear mix of two colours.
	std::uint32_t mix(std::uint32_t a, std::uint32_t b, float t);

	/**
	 * @brief Triangulate a simple polygon by ear clipping.
	 * @param polygon The outline, either orientation.
	 * @return Index triples into the outline, counter-clockwise.
	 */
	std::vector<std::array<std::uint32_t, 3>>
		triangulate(const std::vector<glm::vec2> &polygon);

	/**
	 * @brief Writes faces into a Mesh with the current look and glow.
	 *
	 * Plan points (glm::vec2) are plan coordinates; altitudes are absolute.
	 * Faces are wound counter-clockwise seen from the side of their normal.
	 */
	class MeshBuilder
	{
		public:
		/// @param mesh The mesh that receives the faces.
		explicit MeshBuilder(Mesh &mesh);

		Look look = Look::Plain;	///< Look of the next faces
		float glow = 0.0f;			///< Glow of the next faces
		/// When >= 0, every face takes this look instead (progress view).
		int forcedLook = -1;
		/// Colour mixed into every face, by tintAmount.
		std::uint32_t tint = 0;
		float tintAmount   = 0.0f;

		/// A triangle with one colour per corner.
		void triangle(const glm::vec3 &a, const glm::vec3 &b,
					  const glm::vec3 &c, const glm::vec3 &normal,
					  std::uint32_t ca, std::uint32_t cb, std::uint32_t cc);
		/// A quad (a, b, c, d around), one colour per corner.
		void quad(const glm::vec3 &a, const glm::vec3 &b, const glm::vec3 &c,
				  const glm::vec3 &d, const glm::vec3 &normal,
				  std::uint32_t ca, std::uint32_t cb, std::uint32_t cc,
				  std::uint32_t cd);
		/// A quad of one colour.
		void quad(const glm::vec3 &a, const glm::vec3 &b, const glm::vec3 &c,
				  const glm::vec3 &d, const glm::vec3 &normal,
				  std::uint32_t rgb);
		/**
		 * @brief A vertical face over the plan segment p0-p1, from z0 to z1.
		 *
		 * Split at 0.30 m above `floor` and 0.20 m under `ceiling` so the
		 * corners darken (ambient occlusion by vertex colours).
		 */
		void wallFace(glm::vec2 p0, glm::vec2 p1, float z0, float z1,
					  const glm::vec3 &normal, std::uint32_t rgb, float floor,
					  float ceiling);
		/// A vertical prism on a convex plan quad, every face.
		void prism(const std::array<glm::vec2, 4> &plan, float z0, float z1,
				   std::uint32_t rgb, bool bottom = true);
		/// An axis-aligned box in model space.
		void box(const glm::vec3 &lo, const glm::vec3 &hi, std::uint32_t rgb);
		/// A box along a 3D segment with a square section (edges, rails).
		void bar(const glm::vec3 &a, const glm::vec3 &b, float size,
				 std::uint32_t rgb);
		/// A flat strip along a plan segment at an altitude, facing up.
		void ribbon(glm::vec2 a, glm::vec2 b, float width, float altitude,
					std::uint32_t rgb);
		/// A flat arc strip around a plan centre, angles in radians.
		void arc(glm::vec2 centre, float radius, float from, float to,
				 float width, float altitude, std::uint32_t rgb,
				 int segments = 24);
		/// A flat polygon at an altitude, facing up or down.
		void polygon(const std::vector<glm::vec2> &outline, float altitude,
					 bool up, std::uint32_t rgb);
		/// A slab: the outline extruded from top - thickness to top.
		void slab(const std::vector<glm::vec2> &outline, float top,
				  float thickness, std::uint32_t rgb);

		private:
		std::uint32_t colour(std::uint32_t rgb) const;
		Mesh &_mesh;
	};

}	 // namespace bim
