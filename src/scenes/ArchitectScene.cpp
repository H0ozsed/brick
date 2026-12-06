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

#include "scenes/ArchitectScene.hpp"

#include <string>

#include <utility/graphic/pose.hpp>

#include "AppContext.hpp"

namespace app::scenes
{
	namespace entities = guillaume::entities;

	using utility::graphic::Color32Bit;
	using utility::graphic::PoseF;

	namespace
	{
		const Color32Bit Basalte(0x1c, 0x2a, 0x2e, 255);
		const Color32Bit BasalteSoft(0x4a, 0x57, 0x5b, 255);
		const Color32Bit Papier(0xfd, 0xfc, 0xf9, 255);
		const Color32Bit Safran(0xe4, 0x98, 0x2b, 255);
		const Color32Bit Lagon(0x2f, 0x8f, 0x89, 255);
	}	 // namespace

	void ArchitectScene::onEnter(void)
	{
		auto &registry = getComponentRegistry();

		// One root, centred by guillaume: an empty spacer on the left keeps
		// the panel on the right of the view, beside the building.
		entities::View::Builder rootBuilder(registry, getEntityRegistry());
		_root = rootBuilder.makeDefaultView(nullptr, PoseF(), {});
		_root->setAxis(entities::View::Axis::Horizontal)
			.setCrossAxisAlignment(entities::View::CrossAxisAlignment::Start);

		entities::View::Builder childBuilder(registry, *_root);
		auto spacer = childBuilder.makeDefaultView(_root, PoseF(), {});
		spacer->setFixedWidth(560.0f).setFixedHeight(10.0f);
		auto panel = childBuilder.makeColorView(_root, PoseF(), Papier, {});
		panel->setAxis(entities::View::Axis::Vertical)
			.setCrossAxisAlignment(entities::View::CrossAxisAlignment::Start)
			.setSpacing(3.0f)
			.setPadding(14.0f)
			.setBorderRadius(6.0f)
			.setFixedWidth(330.0f);

		entities::Text::Builder text(registry, *panel);
		auto brand	= text.makeText(panel, "KASKAD", 13.0f, Safran);
		auto title	= text.makeText(panel, "Brick Chantier", 20.0f, Basalte);
		auto intro	= text.makeText(panel, "Maquette en mètres, sans briques",
									13.0f, BasalteSoft);
		auto head1	= text.makeText(panel, "Éléments", 15.0f, Basalte);
		auto walls	= text.makeText(panel, "Murs béton, parpaing, cloisons",
									13.0f, BasalteSoft);
		auto frame	= text.makeText(panel, "Poteaux et poutres bois ou acier",
									13.0f, BasalteSoft);
		auto slabs	= text.makeText(panel, "Dalles béton, plancher bois",
									13.0f, BasalteSoft);
		auto joins	= text.makeText(panel, "Portes, fenêtres, baies vitrées",
									13.0f, BasalteSoft);
		auto roofs	= text.makeText(panel, "Toiture tuiles, bac acier, terrasse",
									13.0f, BasalteSoft);
		auto head2	= text.makeText(panel, "Vue", 15.0f, Basalte);
		auto orbit	= text.makeText(panel, "Glisser : tourner   Molette : zoom",
									13.0f, BasalteSoft);
		auto keys	= text.makeText(panel, "Flèches : orbite   O : plateau tournant",
									13.0f, BasalteSoft);
		_status		= text.makeText(panel, "Chargement de la maquette...", 13.0f,
									Basalte);
		_message	= text.makeText(panel, " ", 13.0f, Lagon);
		panel->setEntities({ brand, title, intro, head1, walls, frame, slabs,
							 joins, roofs, head2, orbit, keys, _status,
							 _message });
		_root->setEntities({ spacer, panel });

		context().showStatus = [this](const std::string &status) {
			const auto split = status.find("  >  ");
			_status->setContent(status.substr(0, split));
			_message->setContent(split == std::string::npos
									 ? std::string(" ")
									 : status.substr(split + 5));
		};
		context().shownStatus.clear();
	}

	void ArchitectScene::onExit(void)
	{
		context().showStatus = nullptr;
		getEntityRegistry().clearEntities();
		_status.reset();
		_message.reset();
		_root.reset();
	}

}	 // namespace app::scenes
