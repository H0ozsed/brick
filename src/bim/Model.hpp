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
 * @brief The building model of Brick Chantier (`kaskad-bim/1`), in metres.
 *
 * Plain data, no engine and no JSON: scripts/bim.py reads the JSON file and
 * hands the model over as text lines (bim/ModelText.hpp). Plan coordinates:
 * x to the right of the sheet, y to the top (north); altitudes are relative
 * to the level of the element. bim::toWorld() turns them into engine space.
 */

#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>

namespace bim
{
	/// Rendering units per metre: the engine's near plane is 1 unit, so a
	/// metre is drawn 20 units long and walls stay visible 5 cm from the eye.
	constexpr float UnitsPerMetre = 20.0f;

	/**
	 * @brief Plan point and altitude to model space (metres, y up).
	 * @param plan Point of the plan, x right and y north.
	 * @param altitude Height above the project zero.
	 * @return The point with x = plan.x, y = altitude, z = -plan.y.
	 */
	inline glm::vec3 toWorld(glm::vec2 plan, float altitude)
	{
		return { plan.x, altitude, -plan.y };
	}

	/// Progress of an element on site.
	enum class Status { Todo, Doing, Done, Checked };

	/// Material looks drawn by glsl/mesh.frag (written in flags.x).
	enum class Look : int {
		Plain	   = 0,
		Unlit	   = 1,
		Concrete   = 2,
		Block	   = 3,
		Brick	   = 4,
		Wood	   = 5,
		Slate	   = 6,
		Glass	   = 7,
		Plaster	   = 8,
		Ghost	   = 9,
		Grass	   = 10,
		Tile	   = 11,
		Steel	   = 12,
		Metal	   = 13,
		Cladding   = 14,
		Insulation = 15,
		Poche	   = 16,	///< Cut wall in plan view: hatched, unlit
	};

	/// The look of a material code of the JSON file ("concrete", "block"...).
	Look lookOf(const std::string &code);

	/// "todo", "doing", "done" or "checked" to a Status (Todo if unknown).
	Status statusOf(const std::string &text);
	/// A Status as written in the file.
	const char *statusName(Status status);
	/// A Status in French, for the interface.
	const char *statusLabel(Status status);

	/// A material of the project.
	struct Material {
		std::string id;		  ///< "parpaing"
		std::string code;	  ///< Look name: "block"
		std::uint32_t rgb = 0xb0b0b0;
		std::string label;	  ///< "Parpaing creux 20"
	};

	/// One layer of a wall build-up, from the outside in.
	struct Layer {
		std::string material;
		float thickness = 0.0f;
		bool core		= false;	///< The load-bearing layer
	};

	/// A wall build-up.
	struct WallType {
		std::string id;
		std::vector<Layer> layers;
		std::string label;
		/// Sum of the layers, in metres.
		float thickness(void) const;
	};

	/// A storey.
	struct Level {
		std::string id;
		float elevation = 0.0f;	   ///< Finished floor, from the project zero
		float height	= 2.7f;	   ///< Floor to floor
		std::string name;
	};

	/// A wall: a polyline of its reference line, extruded.
	struct Wall {
		std::string id, level, type;
		float height = 2.5f;
		float base	 = 0.0f;	///< Bottom, from the level's floor
		std::string reference = "axis";	   ///< exterior, axis or interior
		bool closed			  = false;
		std::string lot		  = "02";
		Status status		  = Status::Todo;
		std::vector<glm::vec2> points;
		/// Number of straight segments.
		int segmentCount(void) const;
	};

	/// A door, window or plain void hosted by one wall segment.
	struct Opening {
		std::string id, kind, wall;
		int segment	 = 0;
		float offset = 0.0f;	///< From the segment start to the opening edge
		float width	 = 0.9f;
		float height = 2.15f;
		float sill	 = 0.0f;	   ///< From the level's floor
		std::string hinge = "start";	///< start or end of the opening
		std::string swing = "left";	   ///< Side of the oriented segment
		std::string catalog = "-";
		std::string lot		= "04";
		Status status		= Status::Todo;
		std::string frame = "alu", leaf = "alu";
		int leaves = 1;
		/// True for the kinds with a swinging leaf (door).
		bool swings(void) const
		{
			return kind == "door";
		}
		/// True for windows, french windows and sliding bays.
		bool glazed(void) const
		{
			return kind == "window" || kind == "french_window"
				|| kind == "sliding";
		}
	};

	/// A floor, base or roof slab: an outline extruded down from `top`.
	struct Slab {
		std::string id, level, kind = "floor";
		float thickness = 0.2f;
		float top		= 0.0f;	   ///< From the level's floor
		std::string material;
		std::string lot = "02";
		Status status	= Status::Todo;
		std::vector<glm::vec2> outline;
	};

	/// A roof on the outline of a closed wall.
	struct Roof {
		std::string id, level, kind = "gable", wall, ridge = "x";
		float pitch		= 40.0f;	///< Percent
		float overhang	= 0.4f;
		float eave		= 2.5f;	   ///< From the level's floor
		float thickness = 0.22f;
		std::string material;
		std::string lot = "03";
		Status status	= Status::Todo;
	};

	/// A post: timber, steel or concrete, or a concrete pad footing.
	struct Column {
		std::string id, level;
		glm::vec2 position { 0.0f };
		float width = 0.2f, depth = 0.2f, height = 2.5f, base = 0.0f;
		std::string material;
		std::string lot = "06";
		Status status	= Status::Todo;
	};

	/// A beam between two plan points, its top at `top`.
	struct Beam {
		std::string id, level;
		glm::vec2 a { 0.0f }, b { 0.0f };
		float width = 0.2f, depth = 0.4f, top = 2.5f;
		std::string material;
		std::string lot = "06";
		Status status	= Status::Todo;
	};

	/// A room: a point inside and, when known, its outline.
	struct Room {
		std::string id, level;
		glm::vec2 seed { 0.0f };
		std::string floor = "-";
		std::vector<glm::vec2> outline;
		std::string name;
		/// Net floor area in square metres (shoelace formula).
		float area(void) const;
	};

	/// A saved point of view for visits and reserves.
	struct Viewpoint {
		std::string id, level;
		glm::vec2 position { 0.0f };
		float yaw = 0.0f, pitch = 0.0f;	   ///< Degrees, yaw 0 looks north
		std::string name;
	};

	/// A punch-list item pinned on an element.
	struct Reserve {
		std::string id, element;
		glm::vec3 point { 0.0f };	 ///< Plan x, plan y, altitude
		std::string lot		 = "02";
		std::string severity = "minor";	   ///< blocking, major or minor
		std::string status	 = "open";	   ///< open, lifted or verified
		std::string title;
	};

	/// A work package.
	struct Lot {
		std::string code, name;
	};

	/// The whole building.
	struct Model {
		std::string name = "Projet";
		std::vector<Lot> lots;
		std::vector<Material> materials;
		std::vector<WallType> wallTypes;
		std::vector<Level> levels;
		std::vector<Wall> walls;
		std::vector<Opening> openings;
		std::vector<Slab> slabs;
		std::vector<Roof> roofs;
		std::vector<Column> columns;
		std::vector<Beam> beams;
		std::vector<Room> rooms;
		std::vector<Viewpoint> viewpoints;
		std::vector<Reserve> reserves;

		/// Lookups by id; nullptr when unknown.
		const Material *material(const std::string &id) const;
		const WallType *wallType(const std::string &id) const;
		const Level *level(const std::string &id) const;
		const Wall *wall(const std::string &id) const;
		/// Elevation of a level, 0 when unknown.
		float elevation(const std::string &levelId) const;
	};

	/// Signed area of a polygon, positive counter-clockwise.
	float signedArea(const std::vector<glm::vec2> &polygon);

}	 // namespace bim
