#include "wilds_lut.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <locale>
#include <map>
#include <utility>
#include <sstream>
#include <stdexcept>
#include <string>

namespace wilds_lut {
namespace {

constexpr int start_side = 41;
constexpr double start_limit = 0.9;
constexpr double pi = 3.14159265358979323846264338327950288;

Rgb subtract(const Rgb &a, const Rgb &b)
{
    return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
}

double dot(const Rgb &a, const Rgb &b)
{
    return a[0]*b[0] + a[1]*b[1] + a[2]*b[2];
}

double squared_distance(const Rgb &a, const Rgb &b)
{
    const Rgb delta = subtract(a, b);
    return dot(delta, delta);
}

double max_difference(const Rgb &a, const Rgb &b)
{
    return std::max({std::abs(a[0]-b[0]), std::abs(a[1]-b[1]), std::abs(a[2]-b[2])});
}

Rgb unit(Rgb rgb)
{
    for (double &value : rgb)
        value = std::clamp(value, 0.0, 1.0);
    return rgb;
}

Rgb grid_point(std::size_t i, int side)
{
    const double spacing = 1.0 / (side - 1);
    return {double(i % side) * spacing, double(i / side % side) * spacing,
            double(i / side / side) * spacing};
}

struct Cell {
    std::array<int, 3> origin;
    Rgb fraction;
};

Cell cell(const Rgb &point, int side)
{
    Cell c{};
    for (int channel = 0; channel < 3; ++channel) {
        const double u = std::clamp(point[channel], 0.0, 1.0) * (side - 1);
        c.origin[channel] = std::min(int(u), side - 2);
        c.fraction[channel] = u - c.origin[channel];
    }
    return c;
}

Rgb trilinear(const Cube &cube, const Rgb &point)
{
    const Cell c = cell(point, cube.side);
    Rgb result{};
    for (int r = 0; r <= 1; ++r)
        for (int g = 0; g <= 1; ++g)
            for (int b = 0; b <= 1; ++b) {
                const double weight = (r ? c.fraction[0] : 1-c.fraction[0])
                                    * (g ? c.fraction[1] : 1-c.fraction[1])
                                    * (b ? c.fraction[2] : 1-c.fraction[2]);
                const Rgb &vertex = cube.samples[((c.origin[2]+b)*cube.side + c.origin[1]+g)
                                                     *cube.side + c.origin[0]+r];
                for (int k = 0; k < 3; ++k)
                    result[k] += vertex[k] * weight;
            }
    return result;
}

double slope(double left, double right)
{
    return left * right > 0 ? 2 * left * right / (left + right) : 0;
}

Rgb cubic_segment(const Rgb &a, const Rgb &b, const Rgb &c, const Rgb &d, double t)
{
    Rgb result{};
    for (int k = 0; k < 3; ++k) {
        const double sa = b[k]-a[k], sb = c[k]-b[k], sc = d[k]-c[k];
        const double left = slope(sa, sb), right = slope(sb, sc);
        result[k] = b[k] + t*(left + t*(3*sb-2*left-right + t*(left+right-2*sb)));
    }
    return result;
}

Rgb response(const std::vector<Rgb> &model, const Rgb &point)
{
    const Cell c = cell(point, model_side);
    int index[3][4];
    for (int k = 0; k < 3; ++k)
        for (int j = 0; j < 4; ++j)
            index[k][j] = std::clamp(c.origin[k] + j - 1, 0, model_side - 1);
    Rgb red[4];
    for (int r = 0; r < 4; ++r) {
        Rgb green[4];
        for (int g = 0; g < 4; ++g) {
            const Rgb *row = &model[(index[0][r]*model_side + index[1][g])*model_side];
            green[g] = cubic_segment(row[index[2][0]], row[index[2][1]], row[index[2][2]],
                                     row[index[2][3]], c.fraction[2]);
        }
        red[r] = cubic_segment(green[0], green[1], green[2], green[3], c.fraction[1]);
    }
    return cubic_segment(red[0], red[1], red[2], red[3], c.fraction[0]);
}

Rgb lab(Rgb color)
{
    color = unit(color);
    for (double &v : color)
        v = v <= .04045 ? v/12.92 : std::pow((v+.055)/1.055, 2.4);
    Rgb xyz{dot(color, {.4124564,.3575761,.1804375}) / .95047,
            dot(color, {.2126729,.7151522,.0721750}),
            dot(color, {.0193339,.1191920,.9503041}) / 1.08883};
    constexpr double t = 6.0/29.0;
    for (double &x : xyz)
        x = x > t*t*t ? std::cbrt(x) : x/(3*t*t)+4.0/29.0;
    return {116*xyz[1]-16, 500*(xyz[0]-xyz[1]), 200*(xyz[1]-xyz[2])};
}

double hue(double b, double a)
{
    const double angle = std::atan2(b, a) * (180/pi);
    return angle < 0 ? angle + 360 : angle;
}

double chroma_factor(double c)
{
    const double c7 = std::pow(c, 7);
    return std::sqrt(c7 / (c7 + 6103515625.0));
}

double de00(const Rgb &first, const Rgb &second)
{
    const auto [l1, a1, b1] = first;
    const auto [l2, a2, b2] = second;
    const double scale = 1 + .5*(1-chroma_factor((std::hypot(a1,b1)+std::hypot(a2,b2))/2));
    const double c1 = std::hypot(scale*a1,b1), c2 = std::hypot(scale*a2,b2);
    const double h1 = hue(b1,scale*a1), h2 = hue(b2,scale*a2);
    const double dh = h2-h1;
    const double wrapped = c1*c2 == 0 ? 0 : std::fmod(dh+540,360)-180;
    const double dh_value = 2*std::sqrt(c1*c2)*std::sin(wrapped*pi/360);
    const double l = (l1+l2)/2, c = (c1+c2)/2;
    const double sum_h = h1+h2;
    const double h = c1*c2 == 0 ? sum_h : (std::abs(dh) <= 180 ? sum_h/2
                                                          : (sum_h < 360 ? (sum_h+360)/2 : (sum_h-360)/2));
    const auto cosd = [](double degrees) { return std::cos(degrees*pi/180); };
    const double t = 1-.17*cosd(h-30)+.24*cosd(2*h)+.32*cosd(3*h+6)-.20*cosd(4*h-63);
    const double l_term = (l-50)*(l-50);
    const double dl = (l2-l1)/(1+.015*l_term/std::sqrt(20+l_term));
    const double dc = (c2-c1)/(1+.045*c);
    const double delta_h = dh_value/(1+.015*c*t);
    const double shift = (h-275)/25;
    const double rt = -2*chroma_factor(c)*std::sin((pi/3)*std::exp(-shift*shift));
    return std::sqrt(std::max(0.0, dl*dl+dc*dc+delta_h*delta_h+rt*dc*delta_h));
}

// Conversion from binary64 avoids a second rounding through binary32.
std::uint16_t encode_half(double x)
{
    if (x == 0)
        return 0;
    int exponent = 0;
    std::frexp(x, &exponent);
    const int shift = std::max(exponent - 11, -24);
    const double scaled = std::ldexp(x, -shift);
    auto mantissa = static_cast<unsigned>(scaled);
    const double remainder = scaled - mantissa;
    if (remainder > .5 || (remainder == .5 && (mantissa & 1)))
        ++mantissa;
    if (exponent < -13)
        return static_cast<std::uint16_t>(mantissa);
    return static_cast<std::uint16_t>((exponent+13)*1024 + mantissa);
}

double decode_half(std::uint16_t bits)
{
    const unsigned exponent = (bits >> 10) & 31;
    const unsigned mantissa = bits & 1023;
    if (exponent == 31)
        return std::numeric_limits<double>::quiet_NaN();
    const double magnitude = exponent ? std::ldexp(1024.0+mantissa, int(exponent)-25)
                                      : std::ldexp(double(mantissa), -24);
    return bits & 0x8000 ? -magnitude : magnitude;
}

double quantize(double x)
{
    return decode_half(encode_half(x));
}

std::uint16_t load_half(const Bytes &bytes, std::size_t offset)
{
    return static_cast<std::uint16_t>(bytes[offset] | (unsigned(bytes[offset+1]) << 8));
}

std::size_t texel_offset(std::size_t i)
{
    return i / neutral_side * row_pitch + i % neutral_side * 8;
}

std::vector<Rgb> read_neutral(const Bytes &neutral)
{
    if (neutral.size() != payload_size)
        throw std::invalid_argument("CommonHDR must have 33 x 33 rows of 512 bytes.");
    std::vector<Rgb> samples(neutral_side * neutral_side * neutral_side);
    for (std::size_t i = 0; i < samples.size(); ++i) {
        const auto offset = texel_offset(i);
        if (load_half(neutral, offset+6) != 0x3c00)
            throw std::invalid_argument("CommonHDR alpha must be one.");
        for (int k = 0; k < 3; ++k) {
            const double x = decode_half(load_half(neutral, offset + 2*k));
            if (!(0 <= x && x <= 1))
                throw std::invalid_argument("CommonHDR RGB is outside [0,1].");
            samples[i][k] = x;
        }
    }
    return samples;
}

Rgb solve_system(std::array<Rgb, 3> matrix, Rgb rhs)
{
    for (int col = 0; col < 3; ++col) {
        int pivot = col;
        for (int row = col+1; row < 3; ++row)
            if (std::abs(matrix[row][col]) > std::abs(matrix[pivot][col]))
                pivot = row;
        std::swap(matrix[col], matrix[pivot]);
        std::swap(rhs[col], rhs[pivot]);
        for (int row = col+1; row < 3; ++row) {
            const double factor = matrix[row][col] / matrix[col][col];
            for (int j = col+1; j < 3; ++j)
                matrix[row][j] -= factor * matrix[col][j];
            rhs[row] -= factor * rhs[col];
        }
    }
    for (int row = 2; row >= 0; --row) {
        for (int col = row+1; col < 3; ++col)
            rhs[row] -= matrix[row][col] * rhs[col];
        rhs[row] /= matrix[row][row];
    }
    return rhs;
}

Rgb refine(Rgb x, const Rgb &target, const std::vector<Rgb> &model, bool perceptual)
{
    const auto evaluate = [&](const Rgb &p) {
        const Rgb value = response(model, p);
        return perceptual ? lab(value) : value;
    };
    constexpr double eps = 1.0/1024;
    for (int iteration = 0; iteration < 18; ++iteration) {
        const Rgb value = evaluate(x);
        const Rgb residual = subtract(target, value);
        double loss = dot(residual, residual);
        std::array<Rgb, 3> columns;
        for (int col = 0; col < 3; ++col) {
            Rgb lo = x, hi = x;
            lo[col] = std::max(0.0, x[col]-eps);
            hi[col] = std::min(1.0, x[col]+eps);
            columns[col] = subtract(evaluate(hi), evaluate(lo));
            for (double &v : columns[col])
                v /= hi[col]-lo[col];
        }
        Rgb rhs;
        std::array<Rgb, 3> matrix;
        for (int row = 0; row < 3; ++row) {
            rhs[row] = dot(columns[row], residual);
            for (int col = 0; col < 3; ++col)
                matrix[row][col] = dot(columns[row], columns[col]) + (row == col ? 1e-6 : 0);
        }
        Rgb step = solve_system(matrix, rhs);
        for (double &component : step)
            component = std::clamp(component, -.125, .125);
        Rgb accepted = x;
        for (double scale : {1.0, .5, .25, .125}) {
            const Rgb trial = unit({x[0]+scale*step[0], x[1]+scale*step[1], x[2]+scale*step[2]});
            const double trial_loss = squared_distance(target, evaluate(trial));
            if (trial_loss < loss) {
                accepted = trial;
                loss = trial_loss;
            }
        }
        const bool converged = max_difference(accepted, x) <= 1e-6;
        x = accepted;
        if (converged)
            break;
    }
    return x;
}

struct Seed {
    Rgb point;
    Rgb color;
    Rgb color_lab;
    double color_norm;
    double lab_norm;
};

std::array<Rgb, 2> nearest(const Rgb &target, const Rgb &target_lab, const std::vector<Seed> &seeds)
{
    const Seed *rgb_seed = &seeds.front(), *lab_seed = rgb_seed;
    double best_rgb = std::numeric_limits<double>::infinity(), best_lab = best_rgb;
    for (const Seed &seed : seeds) {
        const double rgb_loss = seed.color_norm - 2*dot(target, seed.color);
        const double lab_loss = seed.lab_norm - 2*dot(target_lab, seed.color_lab);
        if (rgb_loss < best_rgb) {
            best_rgb = rgb_loss;
            rgb_seed = &seed;
        }
        if (lab_loss < best_lab) {
            best_lab = lab_loss;
            lab_seed = &seed;
        }
    }
    return {rgb_seed->point, lab_seed->point};
}

Rgb invert(const Rgb &base, const Rgb &wanted, const Rgb &wanted_lab,
           const std::vector<Rgb> &model, const std::vector<Seed> &seeds)
{
    const auto [rgb_start, lab_start] = nearest(wanted, wanted_lab, seeds);
    Rgb anchor = base;
    for (double &v : anchor)
        v = std::min(v, start_limit);
    std::array<Rgb, 5> choices{base, refine(anchor, wanted, model, false),
                              refine(rgb_start, wanted, model, false),
                              refine(lab_start, wanted_lab, model, true), lab_start};
    std::array<double, 5> error;
    for (std::size_t i = 0; i < choices.size(); ++i) {
        for (double &v : choices[i])
            v = quantize(v);
        error[i] = de00(wanted_lab, lab(response(model, choices[i])));
    }
    const double ceiling = *std::min_element(error.begin(), error.end()) + 1e-9;
    double distance = std::numeric_limits<double>::infinity();
    Rgb best{};
    for (std::size_t i = 0; i < choices.size(); ++i) {
        const double candidate_distance = squared_distance(base, choices[i]);
        if (error[i] <= ceiling && candidate_distance < distance) {
            best = choices[i];
            distance = candidate_distance;
        }
    }
    return best;
}

Rgb prefer_neutral(const Rgb &base, Rgb result, const Rgb &wanted, const Rgb &wanted_lab,
                   const std::vector<Rgb> &model)
{
    const double closest = de00(lab(response(model, result)), wanted_lab);
    for (int pass = 0; pass < 2; ++pass)
        for (int channel = 0; channel < 3; ++channel) {
            // Many slot values give the same black channel. Stay closer to Neutral there,
            // because the game interpolates between texels and would darken their neighbors.
            const double ceiling = closest + (wanted[channel] < 1.0/255 ? .6 : .15);
            for (int i = 0; i < 20; ++i) {
                const double fraction = i == 19 ? .05 : 1 + i*((.05-1)/19);
                Rgb trial = result;
                trial[channel] = quantize(result[channel] + fraction*(base[channel]-result[channel]));
                if (trial[channel] == result[channel])
                    break;
                if (de00(lab(response(model, trial)), wanted_lab) <= ceiling)
                    result = trial;
            }
        }
    return result;
}

bool identity(const Cube &grade)
{
    if (grade.side == 0 && grade.samples.empty())
        return true;
    if (grade.side < 2 || grade.side > 256 ||
        grade.samples.size() != std::size_t(grade.side)*grade.side*grade.side)
        throw std::invalid_argument("Invalid 3D CUBE lattice.");
    bool same = true;
    for (std::size_t i = 0; i < grade.samples.size(); ++i) {
        for (double v : grade.samples[i])
            if (!std::isfinite(v))
                throw std::invalid_argument("The CUBE contains nonfinite values.");
        same &= max_difference(grade.samples[i], grid_point(i, grade.side)) <= 5e-9;
    }
    return same;
}

double parse_number(const std::string &word)
{
    std::istringstream input(word);
    input.imbue(std::locale::classic());
    double value;
    char extra;
    if (!(input >> value) || (input >> extra) || !std::isfinite(value))
        throw std::invalid_argument("Invalid numeric CUBE entry.");
    return value;
}

} // namespace

Cube parse_cube(std::string_view text)
{
    if (text.substr(0, 3) == "\xef\xbb\xbf")
        text.remove_prefix(3);
    if (text.find_first_not_of(" \t\r\n\v\f") == std::string_view::npos)
        return {};
    std::istringstream input{std::string(text)};
    input.imbue(std::locale::classic());
    Cube cube;
    std::string line;
    while (std::getline(input, line)) {
        const auto comment = line.find('#');
        std::istringstream row(line.substr(0, comment));
        row.imbue(std::locale::classic());
        std::string key;
        if (!(row >> key) || key == "TITLE")
            continue;
        std::vector<std::string> args;
        for (std::string word; row >> word;)
            args.push_back(word);
        if (key == "LUT_3D_SIZE" && cube.side == 0 && args.size() == 1) {
            const double side = parse_number(args.front());
            if (side < 2 || side > 256 || std::floor(side) != side)
                throw std::invalid_argument("CUBE size must be an integer from 2 to 256.");
            cube.side = int(side);
        } else if (key == "DOMAIN_MIN" || key == "DOMAIN_MAX" || key == "LUT_3D_INPUT_RANGE") {
            std::vector<double> actual;
            for (const auto &arg : args)
                actual.push_back(parse_number(arg));
            const auto expected = key == "LUT_3D_INPUT_RANGE" ? std::vector<double>{0,1}
                : std::vector<double>(3, key == "DOMAIN_MIN" ? 0 : 1);
            if (actual != expected)
                throw std::invalid_argument("The grading must use the unit CUBE input domain.");
        } else if (args.size() == 2) {
            cube.samples.push_back({parse_number(key), parse_number(args[0]), parse_number(args[1])});
        } else {
            throw std::invalid_argument("Unsupported CUBE record: " + line);
        }
    }
    if (cube.side == 0 || cube.samples.size() != std::size_t(cube.side)*cube.side*cube.side)
        throw std::invalid_argument("Invalid 3D CUBE lattice.");
    return cube;
}

std::vector<Rgb> read_model(const Bytes &data)
{
    static_assert(sizeof(double) == 8 && std::numeric_limits<double>::is_iec559);
    std::vector<Rgb> model(model_side*model_side*model_side);
    if (data.size() != model.size()*3*8)
        throw std::invalid_argument("F v2 must have 33^3 interleaved RGB doubles.");
    std::size_t offset = 0;
    for (Rgb &sample : model)
        for (double &value : sample) {
            std::uint64_t bits = 0;
            for (int byte = 0; byte < 8; ++byte)
                bits |= std::uint64_t(data[offset++]) << (8*byte);
            std::memcpy(&value, &bits, sizeof(value));
            if (!std::isfinite(value))
                throw std::invalid_argument("F v2 contains nonfinite values.");
        }
    return model;
}

Result convert(const Cube &grade, const Bytes &neutral, const std::vector<Rgb> &model,
               const ProgressCallback &progress)
{
    const auto notify = [&](Phase phase, std::size_t done, std::size_t total) {
        return !progress || progress({phase, done, total});
    };
    constexpr std::size_t count = start_side*start_side*start_side;
    if (!notify(Phase::prepare, 0, count))
        return {Status::cancelled, {}};
    if (model.size() != model_side*model_side*model_side ||
        !std::all_of(model.begin(), model.end(), [](const Rgb &p) {
            return std::all_of(p.begin(), p.end(), [](double v) { return std::isfinite(v); });
        }))
        throw std::invalid_argument("Invalid F v2 lattice.");
    const auto original = read_neutral(neutral);
    if (identity(grade)) {
        if (!notify(Phase::convert, original.size(), original.size()))
            return {Status::cancelled, {}};
        return {Status::complete, neutral};
    }

    std::vector<Seed> seeds;
    seeds.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        Rgb point = grid_point(i, start_side);
        for (double &v : point)
            v *= start_limit;
        const Rgb color = response(model, point);
        const Rgb color_lab = lab(color);
        seeds.push_back({point, color, color_lab, dot(color, color), dot(color_lab, color_lab)});
        if ((i+1) % 512 == 0 && !notify(Phase::prepare, i+1, count))
            return {Status::cancelled, {}};
    }
    if (!notify(Phase::prepare, count, count))
        return {Status::cancelled, {}};

    std::map<Rgb, Rgb> converted;
    Bytes payload(payload_size, 0);
    for (std::size_t i = 0; i < original.size(); ++i) {
        if (i % 64 == 0 && !notify(Phase::convert, i, original.size()))
            return {Status::cancelled, {}};
        const auto [entry, inserted] = converted.try_emplace(original[i], original[i]);
        if (inserted) {
            const Rgb value = response(model, entry->first);
            const Rgb target = unit(trilinear(grade, value));
            if (max_difference(target, value) > 1e-12) {
                const Rgb target_lab = lab(target);
                const Rgb best = invert(entry->first, target, target_lab, model, seeds);
                entry->second = prefer_neutral(entry->first, best, target, target_lab, model);
            }
        }
        const auto offset = texel_offset(i);
        for (int k = 0; k < 3; ++k) {
            const auto bits = encode_half(entry->second[k]);
            payload[offset+2*k] = static_cast<std::uint8_t>(bits);
            payload[offset+2*k+1] = static_cast<std::uint8_t>(bits >> 8);
        }
        payload[offset+7] = 0x3c;
    }
    if (!notify(Phase::convert, original.size(), original.size()))
        return {Status::cancelled, {}};
    return {Status::complete, std::move(payload)};
}

Result convert(std::string_view cube, const Bytes &neutral, const std::vector<Rgb> &model,
               const ProgressCallback &progress)
{
    return convert(parse_cube(cube), neutral, model, progress);
}

} // namespace wilds_lut

