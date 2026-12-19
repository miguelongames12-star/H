#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJGameLevel.hpp>
#include <algorithm>
#include <random>
#include <vector>

using namespace geode::prelude;

// Una accion = "en esta posicion X, presiona o suelta".
struct Accion {
    float x;
    bool presionar;
};

namespace Bot {
    inline std::vector<Accion> mejorPlan;   // el plan que llego mas lejos
    inline std::vector<Accion> planActual;  // el plan de este intento
    inline size_t indice = 0;
    inline float mejorX = 0.f;
    inline int intentos = 0;
    inline std::mt19937 rng{std::random_device{}()};

    inline float azar(float a, float b) {
        return std::uniform_real_distribution<float>(a, b)(rng);
    }
    inline bool activo() {
        return Mod::get()->getSettingValue<bool>("bot-activo");
    }
    inline bool modoSeguro() {
        return Mod::get()->getSettingValue<bool>("auto-safe-mode");
    }

    inline void borrarTodo() {
        mejorPlan.clear();
        planActual.clear();
        indice = 0;
        mejorX = 0.f;
        intentos = 0;
    }

    // Copia el mejor plan, borra lo que hizo cerca de donde murio
    // y prueba una pulsacion nueva ahi.
    inline void prepararIntento() {
        indice = 0;
        planActual = mejorPlan;
        if (mejorPlan.empty() && mejorX <= 0.f) return; // primer intento: sin clicks

        float atras = azar(30.f, 300.f);
        if (azar(0.f, 1.f) < 0.2f) atras = azar(300.f, 900.f); // a veces retrocede mas
        float corte = std::max(0.f, mejorX - atras);

        planActual.erase(
            std::remove_if(planActual.begin(), planActual.end(),
                [corte](Accion const& a) { return a.x > corte; }),
            planActual.end());

        float inicio = corte + azar(0.f, 60.f);
        if (!planActual.empty() && planActual.back().presionar) {
            planActual.push_back({inicio, false});
            inicio += azar(10.f, 40.f);
        }
        planActual.push_back({inicio, true});
        planActual.push_back({inicio + azar(5.f, 120.f), false});
    }

    inline void registrarMuerte(float x) {
        intentos++;
        if (x > mejorX) {
            mejorX = x;
            mejorPlan = planActual;
            log::info("Bot: nuevo mejor avance x={} (intento {})", x, intentos);
        }
    }
}

class $modify(BotPlayLayer, PlayLayer) {
    bool init(GJGameLevel* level, bool useReplay, bool dontCreateObjects) {
        Bot::borrarTodo();
        return PlayLayer::init(level, useReplay, dontCreateObjects);
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        if (!Bot::activo()) return;
        Bot::prepararIntento();
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        if (!Bot::activo()) return;
        if (m_player1->m_isDead) return;

        float x = m_player1->getPositionX();
        while (Bot::indice < Bot::planActual.size() &&
               x >= Bot::planActual[Bot::indice].x) {
            this->handleButton(Bot::planActual[Bot::indice].presionar, 1, true);
            Bot::indice++;
        }
    }

    void destroyPlayer(PlayerObject* player, GameObject* obj) {
        if (Bot::activo() && obj != m_anticheatSpike &&
            player == m_player1 && !m_player1->m_isDead) {
            Bot::registrarMuerte(player->getPositionX());
        }
        PlayLayer::destroyPlayer(player, obj);
    }

    void levelComplete() {
        PlayLayer::levelComplete();
        if (Bot::activo()) {
            Notification::create("¡El bot se pasó el nivel!",
                                 NotificationIcon::Success)->show();
        }
    }
};

// Auto Safe Mode: no guardar el porcentaje mientras juega el bot.
class $modify(BotGJGameLevel, GJGameLevel) {
    void savePercentage(int percent, bool isPracticeMode, int clicks,
                        int attempts, bool isChkValid) {
        if (Bot::activo() && Bot::modoSeguro()) return;
        GJGameLevel::savePercentage(percent, isPracticeMode, clicks,
                                    attempts, isChkValid);
    }
};
