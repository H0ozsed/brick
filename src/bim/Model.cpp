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

#include "bim/Model.hpp"

#include <cmath>

namespace bim
{
	Look lookOf(const std::string &code)
	{
		struct Entry {
			const char *code;
			Look look;
		};
		static const Entry entries[] = {
			{ "plain", Look::Plain },		{ "unlit", Look::Unlit },
			{ "concrete", Look::Concrete }, { "block", Look::Block },
			{ "brick", Look::Brick },		{ "wood", Look::Wood },
			{ "slate", Look::Slate },		{ "glass", Look::Glass },
			{ "plaster", Look::Plaster },	{ "render", Look::Plaster },
			{ "ghost", Look::Ghost },		{ "grass", Look::Grass },
			{ "tile", Look::Tile },			{ "steel", Look::Steel },
			{ "metal", Look::Metal },		{ "cladding", Look::Cladding },
			{ "insulation", Look::Insulation },
		};
		for (const Entry &entry: entries) {
			if (code == entry.code) {
				return entry.look;
			}
		}
		return Look::Plain;
	}

	Status statusOf(const std::string &text)
	{
		if (text == "doing") {
			return Status::Doing;
		}
		if (text == "done") {
			return Status::Done;
		}
		if (text == "checked") {
			return Status::Checked;
		}
		return Status::Todo;
	}

	const char *statusName(Status status)
	{
		switch (status) {
			case Status::Doing:
				return "doing";
			case Status::Done:
				return "done";
			case Status::Checked:
				return "checked";
			default:
				return "todo";
		}
	}

	const char *statusLabel(Status status)
	{
		switch (status) {
			case Status::Doing:
				return "en cours";
			case Status::Done:
				return "fait";
			case Status::Checked:
				return "contrôlé";
			default:
				return "à faire";
		}
	}

	float WallType::thickness(void) const
	{
		float total = 0.0f;
		for (const Layer &layer: layers) {
			total += layer.thickness;
		}
		return total;
	}

	int Wall::segmentCount(void) const
	{
		const int count = static_cast<int>(points.size());
		if (count < 2) {
			return 0;
		}
		return closed ? count : count - 1;
	}

	float signedArea(const std::vector<glm::vec2> &polygon)
	{
		float total = 0.0f;
		for (std::size_t i = 0; i < polygon.size(); ++i) {
			const glm::vec2 a = polygon[i];
			const glm::vec2 b = polygon[(i + 1) % polygon.size()];
			total += a.x * b.y - b.x * a.y;
		}
		return total * 0.5f;
	}

	float Room::area(void) const
	{
		return outline.size() < 3 ? 0.0f : std::abs(signedArea(outline));
	}

	namespace
	{
		template<typename T>
		const T *findById(const std::vector<T> &items, const std::string &id)
		{
			for (const T &item: items) {
				if (item.id == id) {
					return &item;
				}
			}
			return nullptr;
		}
	}	 // namespace

	const Material *Model::material(const std::string &id) const
	{
		return findById(materials, id);
	}

	const WallType *Model::wallType(const std::string &id) const
	{
		return findById(wallTypes, id);
	}

	const Level *Model::level(const std::string &id) const
	{
		return findById(levels, id);
	}

	const Wall *Model::wall(const std::string &id) const
	{
		return findById(walls, id);
	}

	float Model::elevation(const std::string &levelId) const
	{
		const Level *found = level(levelId);
		return found == nullptr ? 0.0f : found->elevation;
	}

}	 // namespace bim
