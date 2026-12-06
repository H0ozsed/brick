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
 * @brief The brick model shared by the renderer, the physics and the files.
 *
 * Units: one world unit is one stud pitch (8 mm). A plate is 0.4 units tall
 * (3.2 mm) and a brick three plates (1.2 units). Grid coordinates are
 * integers: x and z in studs, y in plates. A brick occupies the cells
 * [x, x + width) × [z, z + depth) and the layers [y, y + height), where
 * width and depth are swapped when the brick is turned by 90 or 270 degrees.
 */

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace brick
{
	/// Height of one plate, in world units (stud pitches).
	constexpr float PlateHeight = 0.4f;

	/// Side of the base plate, in studs. The base covers [0, BaseSize)².
	constexpr int BaseSize = 24;

	/// How a part is shaped; every part collides as its box.
	enum class Shape {
		Brick,	  ///< Box with studs on top
		Tile,	  ///< Box with a smooth top
		Slope,	  ///< Wedge: one row of studs at z = 0, slope down to z = depth
		Round,	  ///< Cylinder with one stud
	};

	/// A kind of brick: footprint in studs and height in plates.
	struct Part {
		std::string_view id;	///< Name used in the files, e.g. "2x4"
		int width;				///< Studs along x before rotation
		int depth;				///< Studs along z before rotation
		int height;				///< Height in plates (3 for a brick)
		Shape shape = Shape::Brick;
	};

	/// Every part the application knows, in palette order.
	inline constexpr std::array<Part, 9> Parts { {
		{ "1x1", 1, 1, 3 },
		{ "1x2", 1, 2, 3 },
		{ "1x4", 1, 4, 3 },
		{ "2x2", 2, 2, 3 },
		{ "2x4", 2, 4, 3 },
		{ "plate2x4", 2, 4, 1 },
		{ "slope2x2", 2, 2, 3, Shape::Slope },
		{ "round1x1", 1, 1, 3, Shape::Round },
		{ "tile2x2", 2, 2, 1, Shape::Tile },
	} };

	/**
	 * @brief Find a part by name.
	 * @param id The part name.
	 * @return The part, or nullptr when the name is unknown.
	 */
	inline const Part *findPart(std::string_view id)
	{
		for (const Part &part: Parts) {
			if (part.id == id) {
				return &part;
			}
		}
		return nullptr;
	}

	/// One placed brick, in grid coordinates.
	struct Brick {
		std::string part = "2x4";	   ///< Part name, see Parts
		int x			 = 0;		   ///< First stud along x
		int y			 = 0;		   ///< First plate layer
		int z			 = 0;		   ///< First stud along z
		int rot			 = 0;		   ///< 0, 90, 180 or 270 degrees
		std::uint32_t color = 0xc91a09;	   ///< 0xRRGGBB
		/// Placed off the studs: it is not attached to anything and falls
		/// when the physics runs.
		bool loose = false;
		/// Offset of a loose brick from its grid cell, in world units.
		glm::vec3 offset { 0.0f };
	};

	/// Footprint of a brick after rotation: { studs along x, studs along z }.
	inline std::array<int, 2> footprint(const Brick &brick)
	{
		const Part *part = findPart(brick.part);
		const int width	 = part ? part->width : 1;
		const int depth	 = part ? part->depth : 1;

		if (brick.rot == 90 || brick.rot == 270) {
			return { depth, width };
		}
		return { width, depth };
	}

	/// Height of a brick in plates.
	inline int heightOf(const Brick &brick)
	{
		const Part *part = findPart(brick.part);
		return part ? part->height : 3;
	}

	/// Size of the brick body (studs excluded), in world units, after rotation.
	inline glm::vec3 sizeOf(const Brick &brick)
	{
		const auto [width, depth] = footprint(brick);
		return { static_cast<float>(width),
				 static_cast<float>(heightOf(brick)) * PlateHeight,
				 static_cast<float>(depth) };
	}

	/// Centre of the brick body in world space.
	inline glm::vec3 centreOf(const Brick &brick)
	{
		const glm::vec3 size = sizeOf(brick);
		return glm::vec3(static_cast<float>(brick.x),
						 static_cast<float>(brick.y) * PlateHeight,
						 static_cast<float>(brick.z))
			+ size * 0.5f + brick.offset;
	}

	/**
	 * @brief World transform of a brick at rest on the grid.
	 *
	 * The brick meshes are built centred on the origin with the part's own
	 * width along x and depth along z, so the transform is a translation to
	 * the centre and a turn around the vertical axis.
	 */
	inline glm::mat4 restTransform(const Brick &brick)
	{
		glm::mat4 transform = glm::translate(glm::mat4(1.0f), centreOf(brick));
		return glm::rotate(transform,
						   glm::radians(static_cast<float>(brick.rot)),
						   glm::vec3(0.0f, 1.0f, 0.0f));
	}

	/// A whole construction, in build order.
	struct Build {
		std::string name   = "Ma construction";
		std::string author = "Anonyme";
		std::vector<Brick> bricks;
	};
}	 // namespace brick
