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
 * @brief The text form of a bim::Model, exchanged with scripts/bim.py.
 *
 * One element per line, fields separated by spaces, free text last after
 * " | ". The first line is "#kaskad-bim/1". Example:
 *
 *     WALL M1 RDC parpaing-33 2.7 0 exterior closed 02 done 0,0 12,0 12,9 0,9
 *     OPEN P1 door M1 0 8.8 0.9 2.15 0 start left PE90 04 doing alu alu 1
 *
 * Numbers carry at most three decimals, so write(parse(text)) == text for
 * any text written by bim.to_lines().
 */

#include <string>
#include <vector>

#include "bim/Model.hpp"

namespace bim
{
	/**
	 * @brief Read the lines of a model.
	 *
	 * A line that cannot be read is skipped and reported, with its number,
	 * in `errors`; parsing never throws.
	 * @param text The lines, as written by bim.to_lines().
	 * @param errors Receives one message per rejected line.
	 * @return The model.
	 */
	Model parse(const std::string &text, std::vector<std::string> &errors);

	/**
	 * @brief Write a model as lines.
	 * @param model The model.
	 * @return The text, ending with a newline.
	 */
	std::string write(const Model &model);

	/**
	 * @brief A number with at most three decimals and no trailing zero.
	 * @param value The number.
	 * @return "2.7", "0.015", "12" or "-1".
	 */
	std::string number(float value);

}	 // namespace bim
