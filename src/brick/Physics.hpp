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
 * @brief Rigid body simulation of a construction, built on Jolt Physics.
 *
 * Every brick becomes a dynamic box (studs are not simulated). Bricks that
 * sit on each other with at least one stud in common are held together by a
 * fixed constraint that breaks when the force or the torque it carries goes
 * over a strength proportional to the number of studs in common. The base
 * plate can shake ("quake") to test how solid the construction is.
 *
 * Jolt stays out of this header: the application only sees glm types.
 */

#include <cstddef>
#include <memory>
#include <vector>

#include <glm/glm.hpp>

#include "brick/Brick.hpp"

namespace brick
{
	/// Physics world of one construction.
	class Physics
	{
	public:
		/// Create an empty world. Initialises Jolt once per process.
		Physics();
		/// Destroy the world and every body in it.
		~Physics();

		Physics(const Physics &)			= delete;
		Physics &operator=(const Physics &) = delete;

		/**
		 * @brief Build the world from the bricks.
		 *
		 * Creates the base plate (top face at y = 0 over [0, BaseSize]² in
		 * x and z), a large floor slightly below it, one dynamic box per
		 * brick at restTransform() and the connections between the bricks.
		 * Loose bricks get no connection. Any previous world is destroyed.
		 *
		 * @param bricks The construction. Body i is brick i.
		 */
		void start(const std::vector<Brick> &bricks);

		/// Destroy every body and constraint. Safe to call when stopped.
		void stop();

		/// True between start() and stop().
		bool running() const;

		/**
		 * @brief Advance the simulation.
		 *
		 * The world moves in fixed 1/60 s steps (zero, one or two per call)
		 * so the bricks break the same way at any frame rate.
		 *
		 * @param dt Elapsed time in seconds, clamped to [0, 1/30].
		 */
		void step(float dt);

		/**
		 * @brief Current world transform of a brick.
		 *
		 * Same convention as restTransform(): translation to the centre of
		 * the brick, then rotation. Equal to restTransform() right after
		 * start().
		 *
		 * @param index Index of the brick given to start().
		 * @return The transform, or the identity when index is out of range
		 * or the world is stopped.
		 */
		glm::mat4 transform(std::size_t index) const;

		/**
		 * @brief Push a brick.
		 *
		 * Applies an impulse a little above the centre of mass so the brick
		 * tips over. Wakes every body.
		 *
		 * @param index Index of the brick given to start().
		 * @param direction Direction of the push (normalised here).
		 * @param strength Impulse, in mass units × world units per second.
		 */
		void push(std::size_t index, const glm::vec3 &direction,
				  float strength);

		/**
		 * @brief Shake the base plate.
		 *
		 * While enabled, the base plate moves back and forth horizontally
		 * (and a little vertically). When disabled it goes back to rest.
		 *
		 * @param enabled True to start the quake, false to stop it.
		 */
		void setQuake(bool enabled);

		/// True while the quake is on.
		bool quake() const;

		/// Number of connections broken since start().
		std::size_t brokenCount() const;

	private:
		struct Impl;
		std::unique_ptr<Impl> _impl;
	};
}	 // namespace brick
