#include "game/ratings.h"

#include <cstdio>
#include <ctime>
#include <fstream>
#include <map>
#include <sstream>

namespace rel::game {

namespace {
const char* ease_name(int e) { return e == 1 ? "começa rápido" : e == 2 ? "constante" : "acelera e freia"; }
}  // namespace

Rating Ratings::from_settings(int score, const ViewSettings& s, bool tour, SurfaceId from, SurfaceId to) {
    Rating r;
    char buf[32] = "";
    const std::time_t now = std::time(nullptr);
    if (const std::tm* tm = std::localtime(&now)) std::strftime(buf, sizeof(buf), "%d/%m/%Y %H:%M:%S", tm);
    r.when = buf;
    r.score = score;
    r.person = s.person;
    r.mode = s.mode;
    r.duration = s.duration;
    r.ease = s.ease;
    r.horizon = s.horizon;
    r.vignette = s.vignette;
    r.fov = s.fov;
    r.nose = s.nose;
    r.tour = tour;
    r.from = surface(from).name;
    r.to = surface(to).name;
    return r;
}

std::vector<RatingSummary> Ratings::summary() const {
    std::map<std::string, std::pair<int, int>> groups;  // soma, quantidade
    for (const Rating& r : items_) {
        const std::string person = std::to_string(r.person) + "ª";
        for (const std::string& key :
             {person + " pessoa", person + " · " + turn_mode_name(static_cast<TurnMode>(r.mode))}) {
            groups[key].first += r.score;
            groups[key].second += 1;
        }
    }
    std::vector<RatingSummary> out;
    for (const auto& [label, v] : groups)
        out.push_back({label, static_cast<float>(v.first) / static_cast<float>(v.second), v.second});
    return out;
}

std::string Ratings::to_text() const {
    std::ostringstream o;
    for (const Rating& r : items_) {
        char line[512];
        std::snprintf(line, sizeof(line),
                      "%s\tnota %d\t%dª pessoa\t%s\tduração %.2fs\tcurva %s\thorizonte %.2fs\tvinheta %.2f\tFOV %.0f\t"
                      "nariz %s\t%s → %s%s\n",
                      r.when.c_str(), r.score, r.person, turn_mode_name(static_cast<TurnMode>(r.mode)), r.duration,
                      ease_name(r.ease), r.horizon, r.vignette, r.fov, r.nose ? "sim" : "não", r.from.c_str(),
                      r.to.c_str(), r.tour ? "\tpasseio automático" : "");
        o << line;
    }
    return o.str();
}

bool Ratings::save(const std::filesystem::path& path) const {
    std::ofstream f(path, std::ios::trunc);
    if (!f) return false;
    for (const Rating& r : items_)
        f << r.when << '\t' << r.score << '\t' << r.person << '\t' << r.mode << '\t' << r.duration << '\t' << r.ease
          << '\t' << r.horizon << '\t' << r.vignette << '\t' << r.fov << '\t' << r.nose << '\t' << r.tour << '\t'
          << r.from << '\t' << r.to << '\n';
    return static_cast<bool>(f);
}

bool Ratings::load(const std::filesystem::path& path) {
    std::ifstream f(path);
    if (!f) return false;
    items_.clear();
    std::string line;
    while (std::getline(f, line)) {
        std::istringstream in(line);
        Rating r;
        std::string field;
        std::vector<std::string> v;
        while (std::getline(in, field, '\t')) v.push_back(field);
        if (v.size() < 13) continue;
        r.when = v[0];
        r.score = std::atoi(v[1].c_str());
        r.person = std::atoi(v[2].c_str());
        r.mode = std::atoi(v[3].c_str());
        r.duration = std::strtof(v[4].c_str(), nullptr);
        r.ease = std::atoi(v[5].c_str());
        r.horizon = std::strtof(v[6].c_str(), nullptr);
        r.vignette = std::strtof(v[7].c_str(), nullptr);
        r.fov = std::strtof(v[8].c_str(), nullptr);
        r.nose = v[9] == "1";
        r.tour = v[10] == "1";
        r.from = v[11];
        r.to = v[12];
        if (r.score >= 1 && r.score <= 5) items_.push_back(r);
    }
    return true;
}

}  // namespace rel::game
