/*
 Copyright (c) 2026 ETIB Corporation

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

#include "scenes/HomeScene.hpp"

#include <cstdlib>
#include <string>

#include <guillaume/theme.hpp>

#include <guillaume/entities/button.hpp>

#include <utility/graphic/pose.hpp>

#include "AppContext.hpp"
#include "scenes/ArchitectScene.hpp"
#include "scenes/gallery/GalleryPages.hpp"

namespace app::scenes
{
	namespace entities = guillaume::entities;
	namespace theme	   = guillaume::theme;

	using guillaume::SchemeColorRole;
	using utility::graphic::PoseF;

	namespace
	{
		/**
		 * @brief Open the gallery page named by GETTING_STARTED_PAGE.
		 *
		 * `GETTING_STARTED_PAGE=6 ./build/bin/getting_started` starts on page
		 * 6 of the gallery (1 to 11, see scenes/gallery/GalleryPages.hpp).
		 * Only on the first entry of the home scene, so the Home buttons work
		 * normally afterwards.
		 * @param home The home scene.
		 */
		void openRequestedPage(HomeScene &home)
		{
			static bool done  = false;
			const char *value = std::getenv("GETTING_STARTED_PAGE");

			if (done || value == nullptr) {
				return;
			}
			done = true;
			switch (std::atoi(value)) {
				case 1:
					home.goToScene<gallery::ButtonsPage>();
					break;
				case 2:
					home.goToScene<gallery::SelectionPage>();
					break;
				case 3:
					home.goToScene<gallery::TextPage>();
					break;
				case 4:
					home.goToScene<gallery::ContainersPage>();
					break;
				case 5:
					home.goToScene<gallery::ListsPage>();
					break;
				case 6:
					home.goToScene<gallery::FeedbackPage>();
					break;
				case 7:
					home.goToScene<gallery::NavigationPage>();
					break;
				case 8:
					home.goToScene<gallery::DrawerPage>();
					break;
				case 9:
					home.goToScene<gallery::MeshPage>();
					break;
				case 10:
					home.goToScene<gallery::ThemePage>();
					break;
				case 11:
					home.goToScene<gallery::StoragePage>();
					break;
				default:
					break;
			}
		}
	}	 // namespace

	void HomeScene::onEnter(void)
	{
		openRequestedPage(*this);

		auto &registry = getComponentRegistry();

		// The root of the scene: a column. guillaume places root entities in
		// front of the camera when the scene is entered.
		entities::View::Builder pageBuilder(registry, getEntityRegistry());
		_page = pageBuilder.makeColorView(
			nullptr, PoseF(),
			guillaume::getActiveColor(SchemeColorRole::Surface), {});
		_page->setAxis(entities::View::Axis::Vertical)
			.setCrossAxisAlignment(entities::View::CrossAxisAlignment::Start)
			.setSpacing(4.0f)
			.setPadding(18.0f)
			.setBorderRadius(20.0f);

		// Children are owned by the column: their builders take it as the
		// registry. Short lines keep the panel narrow, beside the board.
		entities::Text::Builder textBuilder(registry, *_page);
		const auto help = guillaume::getActiveColor(
			SchemeColorRole::OnSurfaceVariant);
		auto title = textBuilder.makeText(
			_page, "Brick", theme::TypeRole::TitleLarge,
			guillaume::getActiveColor(SchemeColorRole::Primary));
		auto build = textBuilder.makeText(
			_page, "Clic poser  X enlever  R tourner  Z annuler",
			theme::TypeRole::BodySmall, help);
		auto parts = textBuilder.makeText(
			_page, "Tab piece  1-6 couleur  F mal emboite",
			theme::TypeRole::BodySmall, help);
		auto tools = textBuilder.makeText(
			_page, "C pipette  V peindre  Y symetrie  I inspiration",
			theme::TypeRole::BodySmall, help);
		auto physics = textBuilder.makeText(
			_page, "G physique  P pousser  T seisme  K boum",
			theme::TypeRole::BodySmall, help);
		auto show = textBuilder.makeText(
			_page, "O plateau tournant  J nuit  M demo",
			theme::TypeRole::BodySmall, help);
		auto files = textBuilder.makeText(
			_page, "F1 sauver  F2 publier  B explorer  L charger  N vider",
			theme::TypeRole::BodySmall, help);
		auto site = textBuilder.makeText(
			_page, "Chantier : U reserve  7 vue  9/0 coupe  H plan  F3 rapport",
			theme::TypeRole::BodySmall, help);
		auto camera = textBuilder.makeText(
			_page, "Camera : clic droit + W A S D Q E   Zoom : - =",
			theme::TypeRole::BodySmall, help);
		_status = textBuilder.makeText(
			_page, "Chargement...", theme::TypeRole::LabelLarge,
			guillaume::getActiveColor(SchemeColorRole::OnSurface));
		_message = textBuilder.makeText(
			_page, " ", theme::TypeRole::BodyMedium,
			guillaume::getActiveColor(SchemeColorRole::Primary));

		// The two interfaces: bricks for everyone, the building site for the
		// trade. A button only leaves a request; the script loads the plan
		// and the workshop switches (src/scripting/Services.hpp).
		entities::View::Builder rowBuilder(registry, *_page);
		auto modes = rowBuilder.makeDefaultView(_page, PoseF(), {});
		modes->setAxis(entities::View::Axis::Horizontal)
			.setCrossAxisAlignment(entities::View::CrossAxisAlignment::Center)
			.setSpacing(8.0f);
		entities::Button::Builder buttonBuilder(registry, *modes);
		auto request = [](const char *what, const char *argument) {
			return [what, argument]() {
				context().scripting.brick.request  = what;
				context().scripting.brick.argument = argument;
			};
		};
		// Brick Chantier opens a building model (assets/bim/), no bricks.
		auto model = [](const char *path) {
			return [path]() {
				context().scripting.bim.request	 = "open";
				context().scripting.bim.argument = path;
			};
		};
		auto bricks = buttonBuilder.makeButton(
			modes, "Briques", request("briques", ""),
			entities::Button::Color::Filled, entities::Button::Shape::Round,
			entities::Button::Size::Small, false);
		auto house = buttonBuilder.makeButton(
			modes, "Chantier maison",
			model("bim/maison.bim.json"),
			entities::Button::Color::Tonal, entities::Button::Shape::Round,
			entities::Button::Size::Small, false);
		auto block = buttonBuilder.makeButton(
			modes, "Immeuble", model("bim/immeuble.bim.json"),
			entities::Button::Color::Tonal, entities::Button::Shape::Round,
			entities::Button::Size::Small, false);
		auto warehouse = buttonBuilder.makeButton(
			modes, "Hangar", model("bim/hangar.bim.json"),
			entities::Button::Color::Tonal, entities::Button::Shape::Round,
			entities::Button::Size::Small, false);
		modes->setEntities({ bricks, house, block, warehouse });

		_page->setEntities({ title, modes, build, parts, tools, physics, show,
							 files, site, camera, _status, _message });

		// Let the host loop update the status line while this scene is shown.
		// The workshop puts its last event after "  >  ": show it below.
		context().showStatus = [this](const std::string &status) {
			// The host shows a building model: switch to its panel.
			if (context().scripting.bim.active) {
				goToScene<ArchitectScene>();
				return;
			}
			const auto split = status.find("  >  ");
			_status->setContent(status.substr(0, split));
			_message->setContent(split == std::string::npos
									 ? std::string(" ")
									 : status.substr(split + 5));
		};
		context().shownStatus.clear();
	}

	void HomeScene::onExit(void)
	{
		context().showStatus = nullptr;
		getEntityRegistry().clearEntities();
		_status.reset();
		_message.reset();
		_page.reset();
	}

}	 // namespace app::scenes
