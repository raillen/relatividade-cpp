// Notas de tontura: depois de cada giro o jogo pergunta "quanto esse giro te
// deixou tonto?" (1 nada, 5 muito). As notas ficam num arquivo de texto (TSV)
// na pasta de dados do jogo, e o painel mostra a media por combinacao.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "game/view.h"

namespace rel::game {

struct Rating {
    std::string when;  // data e hora
    int score = 3;     // 1..5
    int person = 1;
    int mode = 0;
    float duration = 0.6f;
    int ease = 0;
    float horizon = 0.1f;
    float vignette = 0.5f;
    float fov = 75.0f;
    bool nose = false;
    bool tour = false;
    std::string from, to;
};

struct RatingSummary {
    std::string label;  // "1ª pessoa" ou "1ª · Giro"
    float mean = 0.0f;
    int count = 0;
};

class Ratings {
public:
    void add(Rating r) { items_.push_back(std::move(r)); }
    void clear() { items_.clear(); }
    const std::vector<Rating>& items() const { return items_; }

    // Media por camera e por camera + modo de giro, em ordem alfabetica.
    std::vector<RatingSummary> summary() const;

    // Uma nota por linha, para colar na conversa.
    std::string to_text() const;
    bool load(const std::filesystem::path& path);
    bool save(const std::filesystem::path& path) const;

    static Rating from_settings(int score, const ViewSettings& s, bool tour, SurfaceId from, SurfaceId to);

private:
    std::vector<Rating> items_;
};

}  // namespace rel::game
