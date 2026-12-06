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

#include "brick/Physics.hpp"

// Jolt.h must come before every other Jolt header.
#include <Jolt/Jolt.h>

#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Constraints/FixedConstraint.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>

#include <algorithm>
#include <cmath>
#include <mutex>

#include <glm/gtc/quaternion.hpp>

namespace brick
{
	namespace
	{
		// World ----------------------------------------------------------

		constexpr float Gravity		= 25.0f;	///< Units per second²
		constexpr float Density		= 1.0f;		///< Mass per unit³
		constexpr float Friction	= 0.6f;
		constexpr float Restitution = 0.1f;
		constexpr float MaxStep		= 1.0f / 30.0f;	   ///< Longest step
		/// The world always advances by this fixed step (0, 1 or 2 of them
		/// per call), so the breaking forces do not depend on the frame
		/// rate.
		constexpr float FixedStep = 1.0f / 60.0f;

		constexpr unsigned MaxBodies	  = 4096;
		constexpr unsigned MaxBodyPairs	  = 8192;
		constexpr unsigned MaxContacts	  = 4096; ///< Fits in TempMemory
		constexpr unsigned TempMemory	  = 10 * 1024 * 1024;
		constexpr int	   WorkerThreads  = 2;
		constexpr unsigned VelocitySteps  = 15;	   ///< Stiffer stacks
		constexpr unsigned PositionSteps  = 4;

		/// Thickness of the base plate, in world units.
		constexpr float BaseThickness = PlateHeight;
		/// Gap between the bottom of the base plate and the floor.
		constexpr float FloorGap = 0.01f;

		// Connections ----------------------------------------------------

		/// Force a connection holds per stud in common (mass × unit / s²).
		constexpr float ForcePerStud = 1500.0f;
		/// Torque a connection holds per stud in common and per unit of
		/// lever arm. The arm grows with the square of the overlap along
		/// the axis that bends (0.25 for one stud, 1 for two, 4 for four),
		/// so a 1x1 snaps easily and a 2x4 is solid.
		constexpr float TorquePerStud = 500.0f;
		/// Connections cannot break during the first instants, while the
		/// contacts settle.
		constexpr float SettleTime = 0.25f;

		// Push and quake -------------------------------------------------

		/// Height of the push point above the centre of mass.
		constexpr float PushLift = 0.4f;

		/// Peak acceleration is amplitude × (2π × frequency)², about 34
		/// here. Tuned: at 1.2 Hz 1x1 towers fall and 2x4 walls hold; from
		/// about 1.5 Hz walls break too, at 3 Hz everything does.
		constexpr float QuakeAmplitude	= 0.6f;	   ///< Along x, in units
		constexpr float QuakeFrequency	= 1.2f;	   ///< Hz
		constexpr float QuakeSide		= 0.5f;	   ///< z amplitude / x
		constexpr float QuakeLift		= 0.08f;   ///< Vertical, in units
		constexpr float QuakeRamp		= 0.5f;	   ///< Seconds to full
		constexpr float TwoPi			= 6.28318530718f;

		// Layers ---------------------------------------------------------

		namespace Layers
		{
			constexpr JPH::ObjectLayer NonMoving = 0;
			constexpr JPH::ObjectLayer Moving	 = 1;
			constexpr JPH::ObjectLayer Count	 = 2;
		}	 // namespace Layers

		namespace BroadPhaseLayers
		{
			constexpr JPH::BroadPhaseLayer NonMoving(0);
			constexpr JPH::BroadPhaseLayer Moving(1);
			constexpr unsigned			   Count = 2;
		}	 // namespace BroadPhaseLayers

		/// Maps each object layer to its broad phase layer.
		class BroadPhaseLayerMap final: public JPH::BroadPhaseLayerInterface
		{
		public:
			unsigned GetNumBroadPhaseLayers() const override
			{
				return BroadPhaseLayers::Count;
			}

			JPH::BroadPhaseLayer GetBroadPhaseLayer(
				JPH::ObjectLayer layer) const override
			{
				return layer == Layers::NonMoving
					? BroadPhaseLayers::NonMoving
					: BroadPhaseLayers::Moving;
			}

#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
			const char *GetBroadPhaseLayerName(
				JPH::BroadPhaseLayer layer) const override
			{
				return layer == BroadPhaseLayers::NonMoving ? "NonMoving"
															: "Moving";
			}
#endif
		};

		/// Non moving objects only collide with moving ones.
		class ObjectVsBroadPhaseFilter final
			: public JPH::ObjectVsBroadPhaseLayerFilter
		{
		public:
			bool ShouldCollide(JPH::ObjectLayer layer,
							   JPH::BroadPhaseLayer broadPhase) const override
			{
				return layer == Layers::Moving
					|| broadPhase == BroadPhaseLayers::Moving;
			}
		};

		/// Same rule between two object layers.
		class ObjectPairFilter final: public JPH::ObjectLayerPairFilter
		{
		public:
			bool ShouldCollide(JPH::ObjectLayer a,
							   JPH::ObjectLayer b) const override
			{
				return a == Layers::Moving || b == Layers::Moving;
			}
		};

		// Helpers --------------------------------------------------------

		/// Initialise Jolt once per process. Never torn down.
		void initialiseJolt()
		{
			static std::once_flag once;
			std::call_once(once, [] {
				JPH::RegisterDefaultAllocator();
				JPH::Factory::sInstance = new JPH::Factory();
				JPH::RegisterTypes();
			});
		}

		JPH::Vec3 toJolt(const glm::vec3 &v)
		{
			return JPH::Vec3(v.x, v.y, v.z);
		}

		JPH::RVec3 toJoltR(const glm::vec3 &v)
		{
			return JPH::RVec3(v.x, v.y, v.z);
		}

		/// Rotation of a brick around +y, as a Jolt quaternion.
		JPH::Quat rotationOf(const Brick &brick)
		{
			return JPH::Quat::sRotation(
				JPH::Vec3::sAxisY(),
				glm::radians(static_cast<float>(brick.rot)));
		}

		/// Grid box of a brick: [x0, x1) × [y0, y1) × [z0, z1).
		struct Cells {
			int x0, x1, y0, y1, z0, z1;
		};

		Cells cellsOf(const Brick &brick)
		{
			const auto [width, depth] = footprint(brick);
			return { brick.x, brick.x + width,
					 brick.y, brick.y + heightOf(brick),
					 brick.z, brick.z + depth };
		}
	}	 // namespace

	/// One fixed constraint between two bodies, with its strength.
	struct Connection {
		JPH::Ref<JPH::FixedConstraint> constraint;
		float force;			///< Largest force before it breaks
		glm::vec3 torque;		///< Largest torque around x, y and z
		bool broken = false;
	};

	struct Physics::Impl {
		BroadPhaseLayerMap broadPhaseLayers;
		ObjectVsBroadPhaseFilter objectVsBroadPhase;
		ObjectPairFilter objectPairs;

		std::unique_ptr<JPH::TempAllocatorImpl> temp;
		std::unique_ptr<JPH::JobSystemThreadPool> jobs;
		std::unique_ptr<JPH::PhysicsSystem> system;

		std::vector<JPH::BodyID> bodies;	///< One per brick, may be invalid
		std::vector<glm::mat4> rest;		///< restTransform() per brick
		std::vector<Connection> connections;
		JPH::BodyID base;
		JPH::BodyID floor;
		JPH::RVec3 baseRest;

		bool quake		  = false;
		float quakeTime	  = 0.0f;
		float quakeLevel  = 0.0f;	 ///< 0 at rest, 1 at full strength
		bool baseMoving	  = false;	 ///< Base not yet stopped at rest
		float time		  = 0.0f;	 ///< Simulated time since start()
		float pending	  = 0.0f;	 ///< Time not simulated yet
		std::size_t broken = 0;

		/// Wake every brick and the base.
		void activateAll()
		{
			if (!system) {
				return;
			}
			JPH::BodyIDVector ids;
			ids.reserve(bodies.size() + 1);
			for (const JPH::BodyID &id: bodies) {
				if (!id.IsInvalid()) {
					ids.push_back(id);
				}
			}
			if (!base.IsInvalid()) {
				ids.push_back(base);
			}
			if (!ids.empty()) {
				system->GetBodyInterface().ActivateBodies(
					ids.data(), static_cast<int>(ids.size()));
			}
		}

		/// Create a box body. Returns an invalid id when the world is full.
		JPH::BodyID addBox(const JPH::Vec3 &halfExtent,
						   const JPH::RVec3 &position,
						   const JPH::Quat &rotation, JPH::EMotionType motion,
						   JPH::ObjectLayer layer)
		{
			const float radius = std::min(
				JPH::cDefaultConvexRadius, 0.5f * halfExtent.ReduceMin());
			JPH::BoxShapeSettings shape(halfExtent, radius);
			shape.mDensity = Density;
			JPH::ShapeSettings::ShapeResult result = shape.Create();
			if (result.HasError()) {
				return JPH::BodyID();
			}
			JPH::BodyCreationSettings settings(result.Get(), position,
											   rotation, motion, layer);
			settings.mFriction	  = Friction;
			settings.mRestitution = Restitution;
			return system->GetBodyInterface().CreateAndAddBody(
				settings, motion == JPH::EMotionType::Static
					? JPH::EActivation::DontActivate
					: JPH::EActivation::Activate);
		}

		/// Fix two bodies together at a world point.
		void connect(const JPH::BodyID &a, const JPH::BodyID &b,
					 const glm::vec3 &point, int overlapX, int overlapZ)
		{
			if (a.IsInvalid() || b.IsInvalid()) {
				return;
			}
			JPH::FixedConstraintSettings settings;
			settings.mSpace			  = JPH::EConstraintSpace::WorldSpace;
			settings.mAutoDetectPoint = false;
			settings.mPoint1		  = toJoltR(point);
			settings.mPoint2		  = toJoltR(point);

			JPH::BodyInterface &bodiesInterface = system->GetBodyInterface();
			JPH::TwoBodyConstraint *created =
				bodiesInterface.CreateConstraint(&settings, a, b);
			if (created == nullptr) {
				return;
			}
			system->AddConstraint(created);

			const float studs = static_cast<float>(overlapX * overlapZ);
			const float spanX = static_cast<float>(overlapX);
			const float spanZ = static_cast<float>(overlapZ);
			const float armX  = 0.25f * spanZ * spanZ;
			const float armY  = 0.125f * (spanX * spanX + spanZ * spanZ);
			const float armZ  = 0.25f * spanX * spanX;

			Connection connection;
			connection.constraint =
				static_cast<JPH::FixedConstraint *>(created);
			connection.force  = ForcePerStud * studs;
			connection.torque = glm::vec3(armX, armY, armZ)
				* (TorquePerStud * studs);
			connections.push_back(std::move(connection));
		}

		/// Move the base plate along the quake. The strength fades in and
		/// out, so the base never jumps.
		void moveBase(float dt)
		{
			if (base.IsInvalid()) {
				return;
			}
			JPH::BodyInterface &bodiesInterface = system->GetBodyInterface();
			const float goal = quake ? 1.0f : 0.0f;
			if (quakeLevel <= 0.0f && goal <= 0.0f) {
				if (baseMoving) {
					// Already back at rest: this sets its speed to zero.
					bodiesInterface.MoveKinematic(
						base, baseRest, JPH::Quat::sIdentity(), dt);
					baseMoving = false;
				}
				return;
			}
			baseMoving			 = true;
			const float change = dt / QuakeRamp;
			quakeLevel = goal > quakeLevel
				? std::min(goal, quakeLevel + change)
				: std::max(goal, quakeLevel - change);
			quakeTime += dt;

			const float phase	  = TwoPi * QuakeFrequency * quakeTime;
			const float amplitude = QuakeAmplitude * quakeLevel;
			const JPH::RVec3 target = baseRest
				+ JPH::RVec3(
					amplitude * std::sin(phase),
					QuakeLift * quakeLevel * std::sin(2.0f * phase),
					amplitude * QuakeSide * std::sin(0.77f * phase + 1.0f));
			bodiesInterface.MoveKinematic(base, target,
										  JPH::Quat::sIdentity(), dt);
		}

		/// Break every connection that carried more than it can hold.
		void breakOverloaded(float substep)
		{
			JPH::BodyInterface &bodiesInterface = system->GetBodyInterface();
			for (Connection &connection: connections) {
				if (connection.broken) {
					continue;
				}
				JPH::FixedConstraint &constraint = *connection.constraint;
				const float force =
					constraint.GetTotalLambdaPosition().Length() / substep;
				const JPH::Vec3 torque =
					constraint.GetTotalLambdaRotation() / substep;
				const glm::vec3 ratio =
					glm::vec3(torque.GetX(), torque.GetY(), torque.GetZ())
					/ connection.torque;
				const float stress = std::max(force / connection.force,
											  glm::length(ratio));
				if (stress <= 1.0f) {
					continue;
				}
				// The connection already held during this step: give back
				// the impulse it applied, as if it had broken at once. A
				// push then sends the brick flying instead of the tower.
				const JPH::BodyID one = constraint.GetBody1()->GetID();
				const JPH::BodyID two = constraint.GetBody2()->GetID();
				const JPH::Vec3 linear =
					constraint.GetTotalLambdaPosition();
				const JPH::Vec3 angular =
					constraint.GetTotalLambdaRotation();
				const JPH::RVec3 pointOne =
					bodiesInterface.GetCenterOfMassTransform(one)
					* constraint.GetConstraintToBody1Matrix().GetTranslation();
				const JPH::RVec3 pointTwo =
					bodiesInterface.GetCenterOfMassTransform(two)
					* constraint.GetConstraintToBody2Matrix().GetTranslation();

				constraint.SetEnabled(false);
				system->RemoveConstraint(&constraint);
				bodiesInterface.AddImpulse(one, linear, pointOne);
				bodiesInterface.AddAngularImpulse(one, angular);
				bodiesInterface.AddImpulse(two, -linear, pointTwo);
				bodiesInterface.AddAngularImpulse(two, -angular);
				bodiesInterface.ActivateBody(one);
				bodiesInterface.ActivateBody(two);
				connection.broken = true;
				++broken;
			}
		}
	};

	Physics::Physics(): _impl(std::make_unique<Impl>())
	{
		initialiseJolt();
		_impl->temp = std::make_unique<JPH::TempAllocatorImpl>(TempMemory);
		_impl->jobs = std::make_unique<JPH::JobSystemThreadPool>(
			JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers, WorkerThreads);
	}

	Physics::~Physics()
	{
		stop();
	}

	void Physics::start(const std::vector<Brick> &bricks)
	{
		stop();
		Impl &impl = *_impl;

		impl.system = std::make_unique<JPH::PhysicsSystem>();
		impl.system->Init(MaxBodies, 0, MaxBodyPairs, MaxContacts,
						  impl.broadPhaseLayers, impl.objectVsBroadPhase,
						  impl.objectPairs);
		impl.system->SetGravity(JPH::Vec3(0.0f, -Gravity, 0.0f));
		JPH::PhysicsSettings settings = impl.system->GetPhysicsSettings();
		settings.mNumVelocitySteps	  = VelocitySteps;
		settings.mNumPositionSteps	  = PositionSteps;
		impl.system->SetPhysicsSettings(settings);

		// Base plate: kinematic so the quake can move it.
		const float half = 0.5f * static_cast<float>(BaseSize);
		impl.baseRest	 = JPH::RVec3(half, -0.5f * BaseThickness, half);
		impl.base		 = impl.addBox(
			   JPH::Vec3(half, 0.5f * BaseThickness, half), impl.baseRest,
			   JPH::Quat::sIdentity(), JPH::EMotionType::Kinematic,
			   Layers::NonMoving);

		// Floor: catches what falls off the base.
		constexpr float floorHalf  = 500.0f;
		constexpr float floorThick = 1.0f;
		impl.floor				   = impl.addBox(
			JPH::Vec3(floorHalf, 0.5f * floorThick, floorHalf),
			JPH::RVec3(half, -BaseThickness - FloorGap - 0.5f * floorThick,
					   half),
			JPH::Quat::sIdentity(), JPH::EMotionType::Static,
			Layers::NonMoving);

		// Bricks: the box has the part's own width and depth, turned by
		// the body rotation, like the meshes.
		impl.bodies.reserve(bricks.size());
		impl.rest.reserve(bricks.size());
		for (const Brick &brick: bricks) {
			const Part *part   = findPart(brick.part);
			const float width  = part ? static_cast<float>(part->width) : 1.0f;
			const float depth  = part ? static_cast<float>(part->depth) : 1.0f;
			const float height = static_cast<float>(heightOf(brick))
				* PlateHeight;
			impl.rest.push_back(restTransform(brick));
			impl.bodies.push_back(impl.addBox(
				JPH::Vec3(0.5f * width, 0.5f * height, 0.5f * depth),
				toJoltR(centreOf(brick)), rotationOf(brick),
				JPH::EMotionType::Dynamic, Layers::Moving));
		}

		// Connections: B sits on A with at least one stud in common.
		for (std::size_t b = 0; b < bricks.size(); ++b) {
			if (bricks[b].loose) {
				continue;
			}
			const Cells top = cellsOf(bricks[b]);
			const float contact =
				static_cast<float>(top.y0) * PlateHeight;

			if (top.y0 == 0) {
				const int x0 = std::max(top.x0, 0);
				const int x1 = std::min(top.x1, BaseSize);
				const int z0 = std::max(top.z0, 0);
				const int z1 = std::min(top.z1, BaseSize);
				if (x1 > x0 && z1 > z0) {
					impl.connect(impl.base, impl.bodies[b],
								 glm::vec3(0.5f * (x0 + x1), contact,
										   0.5f * (z0 + z1)),
								 x1 - x0, z1 - z0);
				}
			}

			for (std::size_t a = 0; a < bricks.size(); ++a) {
				if (a == b || bricks[a].loose) {
					continue;
				}
				const Cells below = cellsOf(bricks[a]);
				if (below.y1 != top.y0) {
					continue;
				}
				const int x0 = std::max(top.x0, below.x0);
				const int x1 = std::min(top.x1, below.x1);
				const int z0 = std::max(top.z0, below.z0);
				const int z1 = std::min(top.z1, below.z1);
				if (x1 > x0 && z1 > z0) {
					impl.connect(impl.bodies[a], impl.bodies[b],
								 glm::vec3(0.5f * (x0 + x1), contact,
										   0.5f * (z0 + z1)),
								 x1 - x0, z1 - z0);
				}
			}
		}

		impl.system->OptimizeBroadPhase();
		impl.time		= 0.0f;
		impl.pending	= 0.0f;
		impl.quakeTime	= 0.0f;
		impl.quakeLevel = 0.0f;
		impl.baseMoving = false;
		impl.broken		= 0;
		if (impl.quake) {
			impl.activateAll();
		}
	}

	void Physics::stop()
	{
		Impl &impl = *_impl;
		if (!impl.system) {
			return;
		}
		for (Connection &connection: impl.connections) {
			if (!connection.broken) {
				impl.system->RemoveConstraint(connection.constraint);
			}
		}
		impl.connections.clear();

		JPH::BodyIDVector ids;
		for (const JPH::BodyID &id: impl.bodies) {
			if (!id.IsInvalid()) {
				ids.push_back(id);
			}
		}
		for (const JPH::BodyID &id: { impl.base, impl.floor }) {
			if (!id.IsInvalid()) {
				ids.push_back(id);
			}
		}
		if (!ids.empty()) {
			JPH::BodyInterface &bodies = impl.system->GetBodyInterface();
			bodies.RemoveBodies(ids.data(), static_cast<int>(ids.size()));
			bodies.DestroyBodies(ids.data(), static_cast<int>(ids.size()));
		}

		impl.bodies.clear();
		impl.rest.clear();
		impl.base  = JPH::BodyID();
		impl.floor = JPH::BodyID();
		impl.system.reset();
	}

	bool Physics::running() const
	{
		return _impl->system != nullptr;
	}

	void Physics::step(float dt)
	{
		Impl &impl = *_impl;
		if (!impl.system || !(dt > 0.0f)) {
			return;
		}
		impl.pending = std::min(impl.pending + std::min(dt, MaxStep),
								MaxStep);
		while (impl.pending >= FixedStep * 0.999f) {
			impl.pending -= FixedStep;
			impl.moveBase(FixedStep);
			impl.system->Update(FixedStep, 1, impl.temp.get(),
								impl.jobs.get());
			impl.time += FixedStep;
			if (impl.time > SettleTime) {
				impl.breakOverloaded(FixedStep);
			}
		}
		impl.pending = std::max(impl.pending, 0.0f);
	}

	glm::mat4 Physics::transform(std::size_t index) const
	{
		const Impl &impl = *_impl;
		if (!impl.system || index >= impl.bodies.size()) {
			return glm::mat4(1.0f);
		}
		const JPH::BodyID &id = impl.bodies[index];
		if (id.IsInvalid()) {
			return impl.rest[index];
		}
		JPH::RVec3 position;
		JPH::Quat rotation;
		impl.system->GetBodyInterface().GetPositionAndRotation(id, position,
															   rotation);
		const glm::quat turn(rotation.GetW(), rotation.GetX(),
							 rotation.GetY(), rotation.GetZ());
		const glm::vec3 centre(static_cast<float>(position.GetX()),
							   static_cast<float>(position.GetY()),
							   static_cast<float>(position.GetZ()));
		return glm::translate(glm::mat4(1.0f), centre) * glm::mat4_cast(turn);
	}

	void Physics::push(std::size_t index, const glm::vec3 &direction,
					   float strength)
	{
		Impl &impl = *_impl;
		if (!impl.system || index >= impl.bodies.size()
			|| impl.bodies[index].IsInvalid()) {
			return;
		}
		const float length = glm::length(direction);
		if (!(length > 1.0e-6f)) {
			return;
		}
		impl.activateAll();
		JPH::BodyInterface &bodies = impl.system->GetBodyInterface();
		const JPH::BodyID &id	   = impl.bodies[index];
		const JPH::RVec3 point =
			bodies.GetCenterOfMassPosition(id) + JPH::Vec3(0, PushLift, 0);
		bodies.AddImpulse(id, toJolt(direction * (strength / length)), point);
	}

	void Physics::setQuake(bool enabled)
	{
		Impl &impl = *_impl;
		if (enabled == impl.quake) {
			return;
		}
		impl.quake = enabled;
		if (enabled) {
			if (impl.quakeLevel <= 0.0f) {
				impl.quakeTime = 0.0f;
			}
			impl.activateAll();
		}
	}

	bool Physics::quake() const
	{
		return _impl->quake;
	}

	std::size_t Physics::brokenCount() const
	{
		return _impl->broken;
	}
}	 // namespace brick
