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

#include "Architect.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <sstream>

#include <glm/gtc/matrix_transform.hpp>

#include <evan/Engine.hpp>

#include <utility/event/keyboard_event.hpp>
#include <utility/event/mouse_button_event.hpp>
#include <utility/event/mouse_motion_event.hpp>
#include <utility/event/mouse_wheel_event.hpp>
#include <utility/graphic/mesh.hpp>
#include <utility/graphic/vertex.hpp>

#include "bim/ModelText.hpp"
#include "scripting/Services.hpp"

namespace app::desktop
{
	namespace
	{
		/// A bim::Mesh as an evan mesh.
		utility::graphic::Mesh toEngine(const bim::Mesh &mesh)
		{
			std::vector<utility::graphic::VertexF> vertices;
			vertices.reserve(mesh.vertices.size());
			for (const bim::Vertex &v: mesh.vertices) {
				vertices.emplace_back(
					utility::graphic::PositionF(v.position.x, v.position.y,
												v.position.z),
					utility::math::Vector<float, 3> { v.normal.x, v.normal.y,
													  v.normal.z },
					utility::math::Vector<float, 2> { v.flags.x, v.flags.y },
					utility::graphic::Color32Bit(
						static_cast<std::uint8_t>((v.rgb >> 16) & 0xff),
						static_cast<std::uint8_t>((v.rgb >> 8) & 0xff),
						static_cast<std::uint8_t>(v.rgb & 0xff), 255));
			}
			return utility::graphic::Mesh(vertices, mesh.indices);
		}

		const glm::mat4 Hidden = glm::scale(glm::mat4(1.0f), glm::vec3(0.0f));
	}	 // namespace

	Architect::Architect(evan::Engine &engine, scripting::BimBridge &bridge,
						 std::shared_ptr<utility::RessourceProvider> resources)
		: _engine(engine)
		, _bridge(bridge)
	{
		for (const char *name: { "site-concrete", "site-block", "site-wood",
								 "site-glass", "site-steel", "site-tile" }) {
			try {
				_sounds.push_back(resources->loadAudioSource(
					std::string("sounds/") + name + ".wav"));
			} catch (const std::exception &) {
				_sounds.push_back(nullptr);
			}
		}
	}

	Architect::~Architect(void) = default;

	void Architect::clearObjects(void)
	{
		for (const Object &object: _objects) {
			_engine.removeObject(nullptr, object.id);
		}
		_objects.clear();
	}

	void Architect::load(const std::string &lines)
	{
		std::vector<std::string> errors;
		_model = bim::parse(lines, errors);
		for (const std::string &error: errors) {
			std::cerr << "[brick] chantier: " << error << std::endl;
		}
		bim::footprint(_model, _lo, _hi);
		_top = bim::topOf(_model);
		if (!_active) {
			_active		   = true;
			_bridge.active = true;
			_engine.setShouldCaptureViewportInput(false);
		}
		if (_ground == 0) {
			_ground = _engine.addMesh(toEngine(bim::groundMesh(_lo, _hi, -0.15f)),
									  "default_material", "mesh");
			_sky = _engine.addMesh(toEngine(bim::skyMesh(170.0f)),
								   "default_material", "mesh");
		}
		// Frame the whole building, seen from the south-west.
		const glm::vec2 centre = (_lo + _hi) * 0.5f;
		_target				   = bim::toWorld(centre, _top * 0.32f);
		const float radius =
			0.5f * glm::length(glm::vec3(_hi.x - _lo.x, _top, _hi.y - _lo.y));
		float fov = 1.0f;
		try {
			fov = _engine.getView().getVerticalFovRadians();
		} catch (const std::exception &) {
		}
		_distance = radius / std::sin(std::max(0.3f, fov * 0.5f)) * 1.55f;
		std::cout << "[brick] chantier: fov " << fov << " rad, distance "
				  << _distance << " m" << std::endl;
		_yaw	  = -0.62f;
		_pitch	  = 0.50f;
		rebuild();
		_message	 = "Maquette chargée : " + _model.name;
		_messageTime = 5.0f;
		playMaterial("beton");
	}

	void Architect::rebuild(void)
	{
		clearObjects();
		bim::BuildOptions options;
		options.edge = 0.022f;
		for (bim::Part &part: bim::build(_model, options)) {
			if (part.layer == bim::PartLayer::Symbol || part.mesh.indices.empty()) {
				continue;
			}
			Object object;
			object.id	= _engine.addMesh(toEngine(part.mesh), "default_material",
										  "mesh");
			object.part = std::move(part);
			_objects.push_back(std::move(object));
		}
		std::size_t triangles = 0;
		for (const Object &object: _objects) {
			triangles += object.part.mesh.triangleCount();
		}
		std::cout << "[brick] chantier: " << _model.name << ", "
				  << _objects.size() << " objects, " << triangles
				  << " triangles" << std::endl;
	}

	glm::mat4 Architect::viewMatrix(void) const
	{
		const glm::vec3 offset(std::cos(_pitch) * std::sin(_yaw),
							   std::sin(_pitch),
							   std::cos(_pitch) * std::cos(_yaw));
		const glm::vec3 eye = _target + offset * _distance;
		// Aim a little to the right: the building sits left of the panel.
		const glm::vec3 right =
			glm::normalize(glm::cross(_target - eye, glm::vec3(0, 1, 0)));
		return glm::lookAt(eye, _target + right * (_distance * 0.2f),
						   glm::vec3(0, 1, 0));
	}

	void Architect::place(void)
	{
		const auto view		 = _engine.getView();
		const auto position	 = view.getPose().getPosition();
		const auto forward	 = view.getForward();
		const auto up		 = view.getUp();
		const glm::vec3 eye(position.x, position.y, position.z);
		const glm::mat4 engineView = glm::lookAt(
			eye, eye + glm::vec3(forward.x, forward.y, forward.z),
			glm::vec3(up.x, up.y, up.z));
		const glm::mat4 virtualView = viewMatrix();
		_world = glm::inverse(engineView)
			* glm::scale(glm::mat4(1.0f), glm::vec3(bim::UnitsPerMetre))
			* virtualView;
		for (const Object &object: _objects) {
			_engine.setObjectTransform(object.id, _world);
		}
		_engine.setObjectTransform(_ground, _world);
		const glm::vec3 virtualEye =
			glm::vec3(glm::inverse(virtualView)[3]);
		_engine.setObjectTransform(_sky,
								   _world * glm::translate(glm::mat4(1.0f), virtualEye));
	}

	void Architect::playMaterial(const std::string &materialId)
	{
		const bim::Material *material = _model.material(materialId);
		const std::string code		  = material ? material->code : "concrete";
		std::size_t index			  = 0;
		if (code == "block" || code == "brick" || code == "plaster") {
			index = 1;
		} else if (code == "wood") {
			index = 2;
		} else if (code == "glass") {
			index = 3;
		} else if (code == "steel" || code == "metal" || code == "cladding") {
			index = 4;
		} else if (code == "tile" || code == "slate") {
			index = 5;
		}
		if (index < _sounds.size() && _sounds[index]) {
			_sounds[index]->stop();
			_sounds[index]->play();
		}
	}

	void Architect::handle(const std::shared_ptr<utility::event::Event> &event)
	{
		using utility::event::KeyboardEvent;
		using utility::event::MouseButtonEvent;
		using utility::event::MouseMotionEvent;
		using utility::event::MouseWheelEvent;

		if (auto motion = std::dynamic_pointer_cast<MouseMotionEvent>(event)) {
			const auto position = motion->getPosition();
			const glm::vec2 mouse(position.x, position.y);
			if (_dragging) {
				const glm::vec2 delta = mouse - _mouse;
				_yaw -= delta.x * 0.006f;
				_pitch = std::clamp(_pitch + delta.y * 0.004f,
									glm::radians(5.0f), glm::radians(89.0f));
			}
			_mouse = mouse;
			return;
		}
		if (auto button = std::dynamic_pointer_cast<MouseButtonEvent>(event)) {
			const auto position = button->getPosition();
			_mouse				= glm::vec2(position.x, position.y);
			if (button->getButton() == MouseButtonEvent::Button::Left
				|| button->getButton() == MouseButtonEvent::Button::Middle) {
				_dragging = button->isButtonPressed();
			}
			return;
		}
		if (auto wheel = std::dynamic_pointer_cast<MouseWheelEvent>(event)) {
			const float offset = wheel->getOffset().y;
			_distance		   = std::clamp(_distance * (offset > 0 ? 0.9f : 1.1f),
											3.0f, 140.0f);
			return;
		}
		auto key = std::dynamic_pointer_cast<KeyboardEvent>(event);
		if (!key || !key->getIsDownEvent()) {
			return;
		}
		press(static_cast<std::int32_t>(key->getKeycode()));
	}

	void Architect::press(std::int32_t code)
	{
		using Key		   = utility::event::KeyboardEvent::KeyCode;
		const auto keycode = static_cast<Key>(code);
		switch (keycode) {
			case Key::Left:
				_yaw += 0.12f;
				break;
			case Key::Right:
				_yaw -= 0.12f;
				break;
			case Key::Up:
				_pitch = std::min(_pitch + 0.08f, glm::radians(89.0f));
				break;
			case Key::Down:
				_pitch = std::max(_pitch - 0.08f, glm::radians(5.0f));
				break;
			case Key::Minus:
				_distance = std::min(_distance * 1.15f, 140.0f);
				break;
			case Key::Equals:
				_distance = std::max(_distance / 1.15f, 3.0f);
				break;
			case Key::O:
				_turntable	 = !_turntable;
				_message	 = _turntable ? "Plateau tournant" : "Vue fixe";
				_messageTime = 2.0f;
				break;
			default:
				break;
		}
	}

	void Architect::playScriptedKeys(float deltaSeconds)
	{
		// BRICK_KEYS="2:L,3:L": the same scripted keys as the brick mode,
		// letters and "<" ">" "^" "v" for the arrows, "-" and "=".
		const char *script = std::getenv("BRICK_KEYS");
		if (script == nullptr) {
			return;
		}
		_scriptTime += deltaSeconds;
		std::istringstream steps(script);
		std::string step;
		using Key = utility::event::KeyboardEvent::KeyCode;
		for (std::size_t index = 0; std::getline(steps, step, ','); ++index) {
			float at	= 0.0f;
			char letter = 0;
			if (index < _scriptNext
				|| std::sscanf(step.c_str(), "%f:%c", &at, &letter) != 2
				|| _scriptTime < at) {
				continue;
			}
			_scriptNext = index + 1;
			Key key		= static_cast<Key>(
				std::toupper(static_cast<unsigned char>(letter)));
			if (letter == '<') {
				key = Key::Left;
			} else if (letter == '>') {
				key = Key::Right;
			} else if (letter == '^') {
				key = Key::Up;
			} else if (letter == 'v') {
				key = Key::Down;
			}
			press(static_cast<std::int32_t>(key));
		}
	}

	void Architect::frame(float deltaSeconds)
	{
		if (!_bridge.incoming.empty()) {
			const std::string lines = _bridge.incoming;
			_bridge.incoming.clear();
			load(lines);
		}
		if (!_bridge.message.empty()) {
			_message	 = _bridge.message;
			_messageTime = 5.0f;
			_bridge.message.clear();
		}
		if (!_active) {
			return;
		}
		playScriptedKeys(deltaSeconds);
		if (_turntable) {
			_yaw += deltaSeconds * 0.25f;
		}
		place();
		_messageTime = std::max(0.0f, _messageTime - deltaSeconds);
	}

	std::string Architect::status(void) const
	{
		std::size_t done = 0, total = 0;
		auto count = [&](bim::Status status) {
			++total;
			done += status == bim::Status::Done || status == bim::Status::Checked;
		};
		for (const auto &w: _model.walls) {
			count(w.status);
		}
		for (const auto &o: _model.openings) {
			count(o.status);
		}
		for (const auto &s: _model.slabs) {
			count(s.status);
		}
		for (const auto &r: _model.roofs) {
			count(r.status);
		}
		for (const auto &c: _model.columns) {
			count(c.status);
		}
		for (const auto &b: _model.beams) {
			count(b.status);
		}
		std::string line = _model.name + " | " + std::to_string(_model.walls.size())
			+ " murs, " + std::to_string(_model.openings.size()) + " ouvertures | "
			+ std::to_string(total == 0 ? 0 : 100 * done / total) + " % réalisé";
		if (_messageTime > 0.0f && !_message.empty()) {
			line += "  >  " + _message;
		}
		return line;
	}
}	 // namespace app::desktop
