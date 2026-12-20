#include "game/ratings.h"

#include <cstdio>
#include <ctime>
#include <fstream>
#include <map>
#include <sstream>

namespace rel::game {

namespace {
const char* curve(int e) { return ease_name(static_cast<Ease>(e)); }
const char* yes_no(bool b) { return b ? "sim" : "não"; }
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
    r.trigger = s.trigger;
    r.fall_gravity = s.fall_gravity;
    r.fall_delay = s.fall_delay;
    r.fall_duration = s.fall_duration;
    r.fall_ease = s.fall_ease;
    r.fall_pivot_eye = s.fall_pivot_eye;
    r.fall_keep_look = s.fall_keep_look;
    r.fall_zero_velocity = s.fall_zero_velocity;
    r.fall_cue = s.fall_cue;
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
        char line[768];
        const char* trigger = r.trigger == 1 ? "troca pela tecla G" : "troca automática";
        if (static_cast<TurnMode>(r.mode) == TurnMode::Fall) {
            std::snprintf(line, sizeof(line),
                          "%s\tnota %d\t%dª pessoa\tQueda\tgravidade muda em %.2fs\tcâmera espera %.2fs\t"
                          "câmera gira em %.2fs\tcurva %s\tpivô %s\tguarda o olhar %s\tcomeça sem peso %s\t"
                          "aviso %.2fs\t%s\thorizonte %.2fs\tvinheta %.2f\tFOV %.0f\tnariz %s\t%s → %s%s\n",
                          r.when.c_str(), r.score, r.person, r.fall_gravity, r.fall_delay, r.fall_duration,
                          curve(r.fall_ease), r.fall_pivot_eye ? "no olho" : "no centro do corpo",
                          yes_no(r.fall_keep_look), yes_no(r.fall_zero_velocity), r.fall_cue, trigger, r.horizon,
                          r.vignette, r.fov, yes_no(r.nose), r.from.c_str(), r.to.c_str(),
                          r.tour ? "\tpasseio automático" : "");
        } else {
            std::snprintf(line, sizeof(line),
                          "%s\tnota %d\t%dª pessoa\t%s\tduração %.2fs\tcurva %s\thorizonte %.2fs\tvinheta %.2f\tFOV %.0f\t"
                          "nariz %s\t%s\t%s → %s%s\n",
                          r.when.c_str(), r.score, r.person, turn_mode_name(static_cast<TurnMode>(r.mode)), r.duration,
                          curve(r.ease), r.horizon, r.vignette, r.fov, yes_no(r.nose), trigger, r.from.c_str(),
                          r.to.c_str(), r.tour ? "\tpasseio automático" : "");
        }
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
          << r.from << '\t' << r.to << '\t' << r.trigger << '\t' << r.fall_gravity << '\t' << r.fall_delay << '\t'
          << r.fall_duration << '\t' << r.fall_ease << '\t' << r.fall_pivot_eye << '\t' << r.fall_keep_look << '\t'
          << r.fall_zero_velocity << '\t' << r.fall_cue << '\n';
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
        // Colunas novas (troca por tecla e modo Queda): arquivos antigos nao tem.
        if (v.size() >= 22) {
            r.trigger = std::atoi(v[13].c_str());
            r.fall_gravity = std::strtof(v[14].c_str(), nullptr);
            r.fall_delay = std::strtof(v[15].c_str(), nullptr);
            r.fall_duration = std::strtof(v[16].c_str(), nullptr);
            r.fall_ease = std::atoi(v[17].c_str());
            r.fall_pivot_eye = v[18] == "1";
            r.fall_keep_look = v[19] == "1";
            r.fall_zero_velocity = v[20] == "1";
            r.fall_cue = std::strtof(v[21].c_str(), nullptr);
        }
        if (r.score >= 1 && r.score <= 5) items_.push_back(r);
    }
    return true;
}

}  // namespace rel::game
