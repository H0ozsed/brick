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
 * @brief Meshes of the building elements of a bim::Model.
 *
 * Walls are cut around their openings without booleans: piers between
 * openings, sills under windows, lintels over every bay, and the reveals
 * (tableaux) in the thickness. Doors get a frame and a leaf that turns on
 * its hinges, windows a frame, sashes, glazing and sills. Slabs, roofs,
 * columns and beams follow. Each element gives one or more Parts, so the
 * host can show, hide, animate or recolour it alone.
 */

#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "bim/Mesh.hpp"
#include "bim/Model.hpp"

namespace bim
{
	/// What a part shows, to filter by view.
	enum class PartLayer : int {
		Structure,	  ///< Walls and their openings' reveals
		Joinery,	  ///< Frames, glazing, sills
		Leaf,		  ///< A door leaf, turning on its hinges
		Slab,		  ///< Slabs and floor finishes
		Roof,		  ///< Roof and gables
		Frame,		  ///< Columns and beams
		Symbol,		  ///< Plan symbols: door swings, window lines
	};

	/// One engine object: the mesh of (part of) an element.
	struct Part {
		std::string element;	///< Id of the element, for picking
		std::string level;		///< Level of the element
		PartLayer layer = PartLayer::Structure;
		Mesh mesh;
		/// A door leaf turns by angle * swingSign around +Y at `pivot`.
		glm::vec3 pivot { 0.0f };
		float swingSign = 1.0f;
		glm::vec3 lo { 0.0f }, hi { 0.0f };	   ///< Bounds of the mesh
	};

	/// How to build.
	struct BuildOptions {
		/// Height of the cutting plane above each floor; 0 draws everything
		/// (3D), 1.20 draws the plan view (walls cut, no roof, no leaves).
		float cut = 0.0f;
		/// Only the elements of this level (empty: all levels).
		std::string level;
		/// Size of the architect's edges in metres; 0 for none.
		float edge = 0.02f;
		/// Progress view: elements to do are ghosts, in progress tinted.
		bool progress = false;
		/// Element drawn as selected (Safran edges, slight glow).
		std::string selected;
	};

	/**
	 * @brief Build every element of the model.
	 * @param model The model.
	 * @param options What to build.
	 * @return The parts, with their bounds.
	 */
	std::vector<Part> build(const Model &model, const BuildOptions &options);

	/// A wall face for the walk-through collisions, in plan coordinates.
	struct Segment2D {
		glm::vec2 a { 0.0f }, b { 0.0f };
	};

	/**
	 * @brief The outlines a person walking on a level cannot cross.
	 *
	 * Walls and columns at body height; doors, garage doors and voids are
	 * open.
	 * @param model The model.
	 * @param level Id of the level walked on.
	 * @return Plan segments.
	 */
	std::vector<Segment2D> collisionSegments(const Model &model,
											 const std::string &level);

	/**
	 * @brief The ground around the building: grass, a contact shadow along
	 * the footprint and sand further away.
	 * @param lo Footprint minimum, plan coordinates.
	 * @param hi Footprint maximum, plan coordinates.
	 * @param altitude Height of the ground.
	 * @return The mesh.
	 */
	Mesh groundMesh(glm::vec2 lo, glm::vec2 hi, float altitude);

	/**
	 * @brief A sky dome around the origin, unlit: pale Lagon at the horizon,
	 * light Lagon at the zenith, sand below the horizon.
	 * @param radius Radius in metres.
	 * @return The mesh.
	 */
	Mesh skyMesh(float radius);

	/// Footprint of the model in plan coordinates (walls and slabs).
	void footprint(const Model &model, glm::vec2 &lo, glm::vec2 &hi);

	/// Highest point of the model, from the project zero.
	float topOf(const Model &model);

}	 // namespace bim
