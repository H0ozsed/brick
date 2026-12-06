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
 * @brief Brick Chantier on desktop: the building model drawn through evan.
 *
 * The model comes from the script as text lines (host.bim, see
 * src/scripting/Services.hpp); src/bim/ builds the meshes, this class turns
 * them into engine objects. evan keeps its camera: the building is moved
 * in front of it by one world matrix, computed from a virtual camera
 * (orbit around the building), so the engine camera input is switched off
 * while this mode is shown. Model space is in metres and drawn at
 * bim::UnitsPerMetre, so the near plane (1 unit) sits 5 cm from the eye.
 *
 * Controls: left or middle drag turns around the building, the wheel or
 * - and = zoom, the arrows turn, O turns the building like a turntable.
 */

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include <utility/event/event.hpp>
#include <utility/ressource_provider.hpp>
#include <utility/sound/audio_source.hpp>

#include "bim/Geometry.hpp"
#include "bim/Model.hpp"

namespace evan
{
	class Engine;
}

namespace app::scripting
{
	struct BimBridge;
}

namespace app::desktop
{
	/// The building-site mode: a real building model, no bricks.
	class Architect
	{
		public:
		/**
		 * @param engine The engine that draws the building.
		 * @param bridge The model exchanged with the script.
		 * @param resources Loads the material sounds (assets/sounds/).
		 */
		Architect(evan::Engine &engine, scripting::BimBridge &bridge,
				  std::shared_ptr<utility::RessourceProvider> resources);
		~Architect(void);

		/// True once a model has been received: the mode is shown.
		bool active(void) const
		{
			return _active;
		}

		/// Take an input event (only while active).
		void handle(const std::shared_ptr<utility::event::Event> &event);

		/// Take a model from the bridge, place the building, animate.
		void frame(float deltaSeconds);

		/// One line describing the current state, for the panel.
		std::string status(void) const;

		private:
		/// An engine object and the part it draws.
		struct Object {
			std::size_t id = 0;
			bim::Part part;
		};

		void load(const std::string &lines);
		void rebuild(void);
		void clearObjects(void);
		void place(void);
		glm::mat4 viewMatrix(void) const;
		void press(std::int32_t code);
		void playScriptedKeys(float deltaSeconds);
		void playMaterial(const std::string &materialId);

		evan::Engine &_engine;
		scripting::BimBridge &_bridge;
		bool _active = false;

		bim::Model _model;
		std::vector<Object> _objects;
		std::size_t _ground = 0;
		std::size_t _sky	= 0;
		glm::vec2 _lo { 0.0f }, _hi { 10.0f };	  ///< Footprint
		float _top = 6.0f;

		/// Orbit camera, in model space (metres).
		glm::vec3 _target { 0.0f };
		float _yaw		= -0.6f;
		float _pitch	= 0.42f;
		float _distance = 30.0f;
		bool _turntable = false;

		glm::mat4 _world { 1.0f };	  ///< Model space to engine space
		glm::vec2 _mouse { -1.0f };
		bool _dragging = false;
		glm::vec2 _dragFrom { 0.0f };
		float _scriptTime		= 0.0f;
		std::size_t _scriptNext = 0;

		std::string _message;
		float _messageTime = 0.0f;
		std::vector<std::unique_ptr<utility::sound::AudioSource>> _sounds;
	};
}	 // namespace app::desktop
