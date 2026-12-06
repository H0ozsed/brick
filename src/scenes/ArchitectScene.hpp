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

#include <memory>

#include <guillaume/scene.hpp>

#include <guillaume/entities/text.hpp>
#include <guillaume/entities/view.hpp>

namespace app::scenes
{
	/**
	 * @brief The panel of Brick Chantier, in the Kaskad identity.
	 *
	 * Shown instead of the brick help once the host shows a building model
	 * (context().scripting.bim.active). A narrow Papier panel on the right
	 * of the view: project, elements, commands and the status line written
	 * by the host (desktop: platforms/desktop/Architect.cpp).
	 */
	class ArchitectScene: public guillaume::Scene
	{
		public:
		using guillaume::Scene::Scene;

		/// Build the panel.
		void onEnter(void) override;

		/// Remove the panel.
		void onExit(void) override;

		private:
		std::shared_ptr<guillaume::entities::View> _root;	 ///< Spacer + panel
		std::shared_ptr<guillaume::entities::Text> _status;
		std::shared_ptr<guillaume::entities::Text> _message;
	};

}	 // namespace app::scenes
