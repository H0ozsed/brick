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
 * @brief The brick workshop: the 3D board, the bricks and their controls.
 *
 * The workshop draws through evan directly (guillaume lays widgets out in
 * panels and cannot move a mesh freely in space). Everything lives in "board
 * space" (see brick/Brick.hpp); one matrix places the board in front of the
 * camera, tilted towards it, so the same code serves desktop and headset.
 *
 * Controls on desktop: left click places, X removes, R turns, Tab or the
 * wheel changes the part, 1 to 6 the colour, F toggles badly fitted bricks,
 * Z undoes, G starts or stops the physics, P pushes the brick under the
 * cursor, T shakes the board, N clears, F1 saves, F2 publishes, L loads.
 * The engine keeps its own camera: right drag to look, W/A/S/D/Q/E to move.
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

#include "brick/Brick.hpp"
#include "brick/Physics.hpp"

namespace evan
{
	class Engine;
}

namespace app::scripting
{
	struct BrickBridge;
}

namespace app::desktop
{
	/// The interactive brick board.
	class Workshop
	{
		public:
		/**
		 * @param engine The engine that draws the board.
		 * @param bridge The state shared with the script (files, sharing).
		 * @param resources Loads the sound effects (assets/sounds/).
		 */
		Workshop(evan::Engine &engine, scripting::BrickBridge &bridge,
				 std::shared_ptr<utility::RessourceProvider> resources);
		~Workshop(void);

		/// Take an input event before guillaume does.
		void handle(const std::shared_ptr<utility::event::Event> &event);

		/// Advance one frame: physics, ghost brick, transforms, bridge.
		void frame(float deltaSeconds);

		/// One line describing the current state, for the window.
		std::string status(void) const;

		/// Hide every object of the board (Brick Chantier takes the view).
		void hide(void);

		private:
		/// A brick on the board and the engine object that draws it.
		struct Placed {
			brick::Brick brick;
			std::size_t object = 0;
			float age		   = 10.0f;	   ///< Seconds since placed
			bool defect		   = false;	   ///< Site mode: not in the plan
			bool unsupported   = false;	   ///< Site mode: nothing holds it
			std::uint32_t drawn = 0;	   ///< Colour of the current mesh
		};

		/// A bit of dust or confetti, in board space.
		struct Particle {
			std::size_t object	= 0;
			std::uint32_t color = 0;
			glm::vec3 position { 0.0f };
			glm::vec3 velocity { 0.0f };
			float spin = 0.0f;
			float size = 0.2f;
			float life = 0.0f;
		};

		/// Throw `count` particles from under a brick, or confetti.
		void puff(const brick::Brick &from, int count, bool confetti);
		/// Confetti over the board, when a rebuild is finished.
		void celebrate(void);
		/// Drop-in of new bricks and particles.
		void animate(float deltaSeconds);

		std::vector<Particle> _particles;

		/// Act on a key (an evan key code; letters are their capital ASCII).
		void press(std::int32_t code);
		/// BRICK_KEYS="2:I,5:K": press keys at given seconds, for tests.
		void playScriptedKeys(float deltaSeconds);
		float _scriptTime		= 0.0f;
		std::size_t _scriptNext = 0;

		/// Site mode (BTP): an architect's plan shown in blue, every brick
		/// checked against it, progress and defects, and a site report.
		void startSite(const std::vector<brick::Brick> &plan);
		void evaluateSite(void);
		std::string siteReport(void) const;
		bool _site = false;
		bool _showPlan = true;
		std::vector<brick::Brick> _plan;
		std::vector<std::size_t> _planObjects;	  ///< One ghost per plan brick
		std::vector<bool> _planBuilt;
		std::vector<bool> _planHeld;	///< Held once the plan is finished
		std::size_t _defects = 0;
		std::size_t _quakeBroken = 0;	 ///< Connections broken by the test
		bool _quakeDone			 = false;

		/// Work packages ("lots"): foundations, one per floor, roof.
		std::vector<std::string> _phaseNames;
		std::vector<std::size_t> _planPhase;	///< Phase of each plan brick
		std::vector<bool> _phaseDone;
		std::size_t _currentPhase = 0;

		/// A punch-list item (U): a numbered flag planted in the model.
		struct Reserve {
			int id = 0;
			glm::vec3 point { 0.0f };
			std::size_t object = 0;
			std::string note;
		};
		std::vector<Reserve> _reserves;
		void addReserve(void);

		/// Bricks with no chain of studs down to the base plate.
		std::size_t _unsupported = 0;
		/// 7: colour by reality, by work package or by status.
		int _colorMode = 0;
		/// 9 and 0: hide everything from this height up (plates).
		int _cut = 90;

		/// Site diary, in seconds since the site started.
		struct Event {
			float time;
			std::string text;
		};
		std::vector<Event> _events;
		float _siteTime = 0.0f;
		void logEvent(const std::string &text);

		std::size_t _nextObject = 0;	///< Blinking next brick of the plan
		std::string _nextKey;
		std::size_t _craneMast	= 0;	///< A tower crane beside the board
		std::size_t _craneJib	= 0;
		float _craneAngle		= 0.0f;

		/// M in site mode or BRICK_DEMO=chantier: the site builds itself,
		/// with two mistakes and a reserve, then the strength test and the
		/// report.
		void runSiteDemo(float deltaSeconds);
		bool _siteDemo			  = false;
		float _siteDemoTime		  = 0.0f;
		std::size_t _siteDemoNext = 0;
		int _siteDemoStage		  = 0;

		/// Zoom of the board, 1 by default; - and = change it, loading a
		/// tall build fits it with fitToBuild().
		void setZoom(float zoom);
		void fitToBuild(void);
		glm::vec3 _boardOrigin { 0.0f };
		float _boardYaw	  = 0.0f;
		float _boardScale = 1.0f;
		float _zoom		  = 1.0f;

		/// O, or 12 s without input: the board turns like a turntable.
		void setBoardAngle(float angle);
		glm::mat4 _boardBase { 1.0f };	  ///< _board before the turn
		float _spin		 = 0.0f;
		bool _turntable	 = false;
		float _idle		 = 0.0f;

		/// C: take the part and colour of the brick under the cursor.
		void eyedropper(void);
		/// V: paint the brick under the cursor with the current colour.
		void paint(void);
		/// Y: every brick also gets its mirror image across the board.
		bool _mirror = false;
		/// K: blow the bricks around the cursor apart.
		void explode(void);
		/// J: switch between sunset and night.
		void setSky(bool night);
		bool _night			   = false;
		std::size_t _skyObject = 0;
		glm::mat4 _skyPose { 1.0f };
		float _skyWidth = 0.0f;
		/// I: drop a random construction, brick by brick.
		void inspire(void);
		std::vector<brick::Brick> _queue;	 ///< Bricks still to drop in
		float _queueTime = 0.0f;
		/// Rebuild chrono, from the first brick placed.
		float _chrono		= 0.0f;
		bool _chronoRunning = false;

		/// The sound effects, made by tools/make_sounds.py.
		enum class Sound {
			Snap,
			Pop,
			Thud,
			Rumble,
			Fanfare,
			Block,	   ///< Site mode: blockwork on mortar
			Concrete,
			Wood,
			Glass,
			Steel,
			Tile,
		};
		/// The sound of the material an element is made of (site mode).
		static Sound materialSound(const brick::Brick &b);
		Sound _siteSound = Sound::Block;
		void play(Sound sound, float pitch = 1.0f);
		std::vector<std::unique_ptr<utility::sound::AudioSource>> _sounds;
		std::size_t _lastBroken = 0;	///< To thud when a connection breaks
		float _thudCooldown		= 0.0f;

		void placeBoard(void);
		std::size_t addObject(const brick::Brick &brick, bool ghost);
		void removeObject(std::size_t object);
		glm::mat4 boardMatrix(void) const { return _board; }

		void updateGhost(void);
		bool pick(glm::vec3 &point, glm::vec3 &normal, int &hitIndex) const;
		int stackHeight(int x, int z, int width, int depth) const;

		void place(void);
		void removeUnderCursor(void);
		void undo(void);
		void clear(void);
		void setPhysics(bool enabled);
		void pushUnderCursor(void);

		/// M or BRICK_DEMO=1: build a scene, push it, then shake it.
		void startDemo(void);
		void runDemo(float deltaSeconds);

		void loadBuild(const std::string &lines, bool guided);
		std::string serialize(void) const;
		void syncBridge(void);

		evan::Engine &_engine;
		scripting::BrickBridge &_bridge;
		brick::Physics _physics;

		glm::mat4 _board { 1.0f };	  ///< Board space to world space
		bool _boardPlaced = false;
		std::size_t _baseObject = 0;
		std::size_t _terrainObject = 0;	 ///< Site mode ground
		std::size_t _floorPlan = 0;	 ///< Site mode: plan drawn on the plinth

		std::vector<Placed> _placed;

		brick::Brick _ghost;			///< The brick that a click places
		std::size_t _ghostObject = 0;
		std::string _ghostKey;			///< Part and colour of _ghostObject
		bool _ghostValid = false;
		bool _looseMode	 = false;

		std::size_t _partIndex	= 4;	///< Index in brick::Parts
		std::size_t _colorIndex = 0;
		int _rotation			= 0;

		glm::vec2 _mouse { -1.0f, -1.0f };

		/// Rebuild mode: the bricks to place, in order.
		std::vector<brick::Brick> _guide;
		std::size_t _guideStep = 0;
		std::size_t _targetObject = 0;	  ///< Blinking next brick
		std::string _targetKey;
		float _blinkTime = 0.0f;

		bool _clickDone	 = false;	 ///< BRICK_CLICK was played
		float _clickTime = 0.0f;
		bool _demo			  = false;	  ///< The demo is running
		float _demoTime		  = 0.0f;
		std::size_t _demoNext = 0;		///< Next demo step

		std::string _message;			///< Last action, shown in status()
		float _messageTime = 0.0f;
	};
}	 // namespace app::desktop
