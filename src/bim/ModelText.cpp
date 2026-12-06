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

#include "bim/ModelText.hpp"

#include <algorithm>
#include <cstdio>
#include <sstream>
#include <stdexcept>

namespace bim
{
	std::string number(float value)
	{
		char text[48];
		std::snprintf(text, sizeof(text), "%.3f", static_cast<double>(value));
		std::string out(text);
		while (!out.empty() && out.back() == '0') {
			out.pop_back();
		}
		if (!out.empty() && out.back() == '.') {
			out.pop_back();
		}
		if (out.empty() || out == "-0") {
			return "0";
		}
		return out;
	}

	namespace
	{
		/// Fields of a line, read one by one; throws on a missing field.
		class Fields
		{
			public:
			explicit Fields(const std::string &head)
				: _in(head)
			{
			}

			std::string word(void)
			{
				std::string value;
				if (!(_in >> value)) {
					throw std::runtime_error("champ manquant");
				}
				return value;
			}

			float real(void)
			{
				const std::string text = word();
				std::size_t used	   = 0;
				const float value	   = std::stof(text, &used);
				if (used != text.size()) {
					throw std::runtime_error("nombre illisible : " + text);
				}
				return value;
			}

			int integer(void)
			{
				return std::stoi(word());
			}

			glm::vec2 point(const std::string &text)
			{
				const std::size_t comma = text.find(',');
				if (comma == std::string::npos) {
					throw std::runtime_error("point illisible : " + text);
				}
				return { std::stof(text.substr(0, comma)),
						 std::stof(text.substr(comma + 1)) };
			}

			glm::vec2 point(void)
			{
				return point(word());
			}

			/// Every remaining field as a point.
			std::vector<glm::vec2> points(void)
			{
				std::vector<glm::vec2> result;
				std::string text;
				while (_in >> text) {
					result.push_back(point(text));
				}
				return result;
			}

			private:
			std::istringstream _in;
		};

		std::string pointText(glm::vec2 p)
		{
			return number(p.x) + "," + number(p.y);
		}

		std::string pointsText(const std::vector<glm::vec2> &points)
		{
			std::string out;
			for (const glm::vec2 &p: points) {
				out += " " + pointText(p);
			}
			return out;
		}

		std::string hexColor(std::uint32_t rgb)
		{
			char text[8];
			std::snprintf(text, sizeof(text), "%06x", rgb & 0xffffffu);
			return text;
		}

		void readLine(Model &model, const std::string &line)
		{
			const std::size_t bar	= line.find(" | ");
			const std::string head	= line.substr(0, bar);
			const std::string label = bar == std::string::npos
				? std::string()
				: line.substr(bar + 3);
			Fields f(head);
			const std::string kind = f.word();

			if (kind == "PROJ") {
				model.name = label;
			} else if (kind == "LOT") {
				model.lots.push_back({ f.word(), label });
			} else if (kind == "MAT") {
				Material m;
				m.id			   = f.word();
				m.code			   = f.word();
				const std::string c = f.word();
				m.rgb = static_cast<std::uint32_t>(std::stoul(c, nullptr, 16));
				m.label = label;
				model.materials.push_back(m);
			} else if (kind == "WTYPE") {
				std::istringstream in(head);
				std::string word;
				WallType type;
				in >> word >> type.id;
				while (in >> word) {
					const std::size_t colon = word.find(':');
					if (colon == std::string::npos) {
						throw std::runtime_error("couche illisible : " + word);
					}
					Layer layer;
					layer.material = word.substr(0, colon);
					if (!layer.material.empty()
						&& layer.material.back() == '*') {
						layer.core = true;
						layer.material.pop_back();
					}
					layer.thickness = std::stof(word.substr(colon + 1));
					type.layers.push_back(layer);
				}
				type.label = label;
				model.wallTypes.push_back(type);
			} else if (kind == "LEVEL") {
				Level level;
				level.id		= f.word();
				level.elevation = f.real();
				level.height	= f.real();
				level.name		= label;
				model.levels.push_back(level);
			} else if (kind == "WALL") {
				Wall w;
				w.id		= f.word();
				w.level		= f.word();
				w.type		= f.word();
				w.height	= f.real();
				w.base		= f.real();
				w.reference = f.word();
				w.closed	= f.word() == "closed";
				w.lot		= f.word();
				w.status	= statusOf(f.word());
				w.points	= f.points();
				if (w.points.size() < 2) {
					throw std::runtime_error("mur sans points");
				}
				model.walls.push_back(w);
			} else if (kind == "OPEN") {
				Opening o;
				o.id	  = f.word();
				o.kind	  = f.word();
				o.wall	  = f.word();
				o.segment = f.integer();
				o.offset  = f.real();
				o.width	  = f.real();
				o.height  = f.real();
				o.sill	  = f.real();
				o.hinge	  = f.word();
				o.swing	  = f.word();
				o.catalog = f.word();
				o.lot	  = f.word();
				o.status  = statusOf(f.word());
				o.frame	  = f.word();
				o.leaf	  = f.word();
				o.leaves  = std::clamp(f.integer(), 0, 8);	// 0: no leaf (gate)
				model.openings.push_back(o);
			} else if (kind == "SLAB") {
				Slab s;
				s.id		= f.word();
				s.level		= f.word();
				s.kind		= f.word();
				s.thickness = f.real();
				s.top		= f.real();
				s.material	= f.word();
				s.lot		= f.word();
				s.status	= statusOf(f.word());
				s.outline	= f.points();
				if (s.outline.size() < 3) {
					throw std::runtime_error("dalle sans contour");
				}
				model.slabs.push_back(s);
			} else if (kind == "ROOF") {
				Roof r;
				r.id		= f.word();
				r.level		= f.word();
				r.kind		= f.word();
				r.wall		= f.word();
				r.ridge		= f.word();
				r.pitch		= f.real();
				r.overhang	= f.real();
				r.eave		= f.real();
				r.thickness = f.real();
				r.material	= f.word();
				r.lot		= f.word();
				r.status	= statusOf(f.word());
				model.roofs.push_back(r);
			} else if (kind == "COL") {
				Column c;
				c.id		 = f.word();
				c.level		 = f.word();
				c.position.x = f.real();
				c.position.y = f.real();
				c.width		 = f.real();
				c.depth		 = f.real();
				c.height	 = f.real();
				c.base		 = f.real();
				c.material	 = f.word();
				c.lot		 = f.word();
				c.status	 = statusOf(f.word());
				model.columns.push_back(c);
			} else if (kind == "BEAM") {
				Beam b;
				b.id	   = f.word();
				b.level	   = f.word();
				b.a		   = f.point();
				b.b		   = f.point();
				b.width	   = f.real();
				b.depth	   = f.real();
				b.top	   = f.real();
				b.material = f.word();
				b.lot	   = f.word();
				b.status   = statusOf(f.word());
				model.beams.push_back(b);
			} else if (kind == "ROOM") {
				Room r;
				r.id	 = f.word();
				r.level	 = f.word();
				r.seed.x = f.real();
				r.seed.y = f.real();
				r.floor	 = f.word();
				r.outline = f.points();
				r.name	  = label;
				model.rooms.push_back(r);
			} else if (kind == "VIEW") {
				Viewpoint v;
				v.id		 = f.word();
				v.level		 = f.word();
				v.position.x = f.real();
				v.position.y = f.real();
				v.yaw		 = f.real();
				v.pitch		 = f.real();
				v.name		 = label;
				model.viewpoints.push_back(v);
			} else if (kind == "RES") {
				Reserve r;
				r.id	   = f.word();
				r.element  = f.word();
				r.point.x  = f.real();
				r.point.y  = f.real();
				r.point.z  = f.real();
				r.lot	   = f.word();
				r.severity = f.word();
				r.status   = f.word();
				r.title	   = label;
				model.reserves.push_back(r);
			} else {
				throw std::runtime_error("type de ligne inconnu : " + kind);
			}
		}
	}	 // namespace

	Model parse(const std::string &text, std::vector<std::string> &errors)
	{
		Model model;
		std::istringstream in(text);
		std::string line;
		int number = 0;
		while (std::getline(in, line)) {
			++number;
			if (!line.empty() && line.back() == '\r') {
				line.pop_back();
			}
			if (line.empty() || line[0] == '#') {
				continue;
			}
			try {
				readLine(model, line);
			} catch (const std::exception &error) {
				errors.push_back("ligne " + std::to_string(number) + " : "
								 + error.what());
			}
		}
		return model;
	}

	std::string write(const Model &model)
	{
		std::ostringstream out;
		out << "#kaskad-bim/1\n";
		out << "PROJ | " << model.name << "\n";
		for (const Lot &lot: model.lots) {
			out << "LOT " << lot.code << " | " << lot.name << "\n";
		}
		for (const Material &m: model.materials) {
			out << "MAT " << m.id << " " << m.code << " " << hexColor(m.rgb)
				<< " | " << m.label << "\n";
		}
		for (const WallType &t: model.wallTypes) {
			out << "WTYPE " << t.id;
			for (const Layer &layer: t.layers) {
				out << " " << layer.material << (layer.core ? "*" : "") << ":"
					<< number(layer.thickness);
			}
			out << " | " << t.label << "\n";
		}
		for (const Level &l: model.levels) {
			out << "LEVEL " << l.id << " " << number(l.elevation) << " "
				<< number(l.height) << " | " << l.name << "\n";
		}
		for (const Wall &w: model.walls) {
			out << "WALL " << w.id << " " << w.level << " " << w.type << " "
				<< number(w.height) << " " << number(w.base) << " "
				<< w.reference << " " << (w.closed ? "closed" : "open") << " "
				<< w.lot << " " << statusName(w.status) << pointsText(w.points)
				<< "\n";
		}
		for (const Opening &o: model.openings) {
			out << "OPEN " << o.id << " " << o.kind << " " << o.wall << " "
				<< o.segment << " " << number(o.offset) << " "
				<< number(o.width) << " " << number(o.height) << " "
				<< number(o.sill) << " " << o.hinge << " " << o.swing << " "
				<< o.catalog << " " << o.lot << " " << statusName(o.status)
				<< " " << o.frame << " " << o.leaf << " " << o.leaves << "\n";
		}
		for (const Slab &s: model.slabs) {
			out << "SLAB " << s.id << " " << s.level << " " << s.kind << " "
				<< number(s.thickness) << " " << number(s.top) << " "
				<< s.material << " " << s.lot << " " << statusName(s.status)
				<< pointsText(s.outline) << "\n";
		}
		for (const Roof &r: model.roofs) {
			out << "ROOF " << r.id << " " << r.level << " " << r.kind << " "
				<< r.wall << " " << r.ridge << " " << number(r.pitch) << " "
				<< number(r.overhang) << " " << number(r.eave) << " "
				<< number(r.thickness) << " " << r.material << " " << r.lot
				<< " " << statusName(r.status) << "\n";
		}
		for (const Column &c: model.columns) {
			out << "COL " << c.id << " " << c.level << " "
				<< number(c.position.x) << " " << number(c.position.y) << " "
				<< number(c.width) << " " << number(c.depth) << " "
				<< number(c.height) << " " << number(c.base) << " "
				<< c.material << " " << c.lot << " " << statusName(c.status)
				<< "\n";
		}
		for (const Beam &b: model.beams) {
			out << "BEAM " << b.id << " " << b.level << " " << pointText(b.a)
				<< " " << pointText(b.b) << " " << number(b.width) << " "
				<< number(b.depth) << " " << number(b.top) << " "
				<< b.material << " " << b.lot << " " << statusName(b.status)
				<< "\n";
		}
		for (const Room &r: model.rooms) {
			out << "ROOM " << r.id << " " << r.level << " " << number(r.seed.x)
				<< " " << number(r.seed.y) << " " << r.floor
				<< pointsText(r.outline) << " | " << r.name << "\n";
		}
		for (const Viewpoint &v: model.viewpoints) {
			out << "VIEW " << v.id << " " << v.level << " "
				<< number(v.position.x) << " " << number(v.position.y) << " "
				<< number(v.yaw) << " " << number(v.pitch) << " | " << v.name
				<< "\n";
		}
		for (const Reserve &r: model.reserves) {
			out << "RES " << r.id << " " << r.element << " "
				<< number(r.point.x) << " " << number(r.point.y) << " "
				<< number(r.point.z) << " " << r.lot << " " << r.severity << " "
				<< r.status << " | " << r.title << "\n";
		}
		return out.str();
	}

}	 // namespace bim
