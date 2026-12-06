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

/**
 * @file
 * @brief Tests of the building model of Brick Chantier (src/bim/).
 *
 * Usage: brick_bim_test <folder of .lines files>. The files are written by
 * `scripts/bim.py lines` from the example models; each one must be read
 * without error and written back identically.
 */

#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "bim/Model.hpp"
#include "bim/ModelText.hpp"

namespace
{
	int failures = 0;

	void expect(bool condition, std::string_view message)
	{
		if (!condition) {
			std::cerr << "FAILED: " << message << std::endl;
			++failures;
		}
	}

	std::string readFile(const std::filesystem::path &path)
	{
		std::ifstream in(path, std::ios::binary);
		std::ostringstream text;
		text << in.rdbuf();
		return text.str();
	}

	/// write(parse(x)) == x for every example model.
	void testRoundTrip(const std::filesystem::path &folder)
	{
		int files = 0;
		for (const auto &entry: std::filesystem::directory_iterator(folder)) {
			if (entry.path().extension() != ".lines") {
				continue;
			}
			++files;
			const std::string text = readFile(entry.path());
			std::vector<std::string> errors;
			const bim::Model model = bim::parse(text, errors);
			for (const std::string &error: errors) {
				std::cerr << entry.path().filename() << ": " << error
						  << std::endl;
			}
			expect(errors.empty(), "the example model reads without error");
			expect(!model.walls.empty() && !model.openings.empty(),
				   "the example model has walls and openings");
			expect(bim::write(model) == text,
				   "write(parse(x)) == x for "
					   + entry.path().filename().string());
		}
		expect(files == 3, "three example models are checked");
	}

	/// A bad line is reported with its number and does not stop the rest.
	void testErrors(void)
	{
		std::vector<std::string> errors;
		const bim::Model model = bim::parse(
			"#kaskad-bim/1\nWALL M1 RDC\nLEVEL RDC 0 2.7 | Rez\nNOPE\n",
			errors);
		expect(errors.size() == 2, "two bad lines are reported");
		expect(!errors.empty() && errors[0].rfind("ligne 2", 0) == 0,
			   "the message gives the line number");
		expect(model.levels.size() == 1, "the good line is kept");
	}

	void testNumbers(void)
	{
		expect(bim::number(2.7f) == "2.7", "2.7");
		expect(bim::number(0.015f) == "0.015", "0.015");
		expect(bim::number(12.0f) == "12", "12");
		expect(bim::number(-0.0001f) == "0", "-0 is 0");
		expect(bim::number(-1.25f) == "-1.25", "-1.25");
	}
}	 // namespace

int main(int argc, char **argv)
{
	if (argc != 2) {
		std::cerr << "usage: " << argv[0] << " <folder of .lines files>"
				  << std::endl;
		return EXIT_FAILURE;
	}
	testNumbers();
	testErrors();
	testRoundTrip(argv[1]);
	if (failures != 0) {
		std::cerr << failures << " expectation(s) failed" << std::endl;
		return EXIT_FAILURE;
	}
	std::cout << "all bim expectations passed" << std::endl;
	return EXIT_SUCCESS;
}
