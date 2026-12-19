#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJGameLevel.hpp>
#include <algorithm>
#include <random>
#include <string>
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
    inline int racha = 0;                   // intentos seguidos sin mejorar
    inline bool escalaCambiada = false;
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
    inline float velocidad() {
        return static_cast<float>(Mod::get()->getSettingValue<double>("velocidad"));
    }

    inline void borrarTodo() {
        mejorPlan.clear();
        planActual.clear();
        indice = 0;
        mejorX = 0.f;
        intentos = 0;
        racha = 0;
    }

    inline void ponerEscala(float f) {
        CCDirector::get()->getScheduler()->setTimeScale(f);
    }

    // Copia el mejor plan, borra lo que hizo cerca de donde murio
    // y prueba algo distinto ahi.
    inline void prepararIntento() {
        indice = 0;
        planActual = mejorPlan;
        if (mejorPlan.empty() && mejorX <= 0.f) return; // primer intento: sin clicks

        // Retrocede mas mientras mas fallos seguidos lleve
        float atras = azar(30.f, 200.f) + std::min(racha, 40) * 12.f;
        if (azar(0.f, 1.f) < 0.1f) atras += azar(200.f, 700.f);
        atras = std::min(atras, 1200.f);
        float corte = std::max(0.f, mejorX - atras);

        planActual.erase(
            std::remove_if(planActual.begin(), planActual.end(),
                [corte](Accion const& a) { return a.x > corte; }),
            planActual.end());

        // A veces quita la ultima accion, a veces la mueve un poquito
        if (!planActual.empty() && azar(0.f, 1.f) < 0.1f) {
            planActual.pop_back();
        } else if (!planActual.empty() && azar(0.f, 1.f) < 0.25f) {
            float minX = planActual.size() > 1
                ? planActual[planActual.size() - 2].x : 0.f;
            planActual.back().x =
                std::max(minX, planActual.back().x + azar(-12.f, 12.f));
        }

        // Agrega una pulsacion nueva (corta casi siempre, larga a veces)
        float inicio = corte + azar(0.f, 60.f);
        if (!planActual.empty()) {
            inicio = std::max(inicio, planActual.back().x + 2.f);
        }
        if (!planActual.empty() && planActual.back().presionar) {
            planActual.push_back({inicio, false});
            inicio += azar(10.f, 40.f);
        }
        float largo = (azar(0.f, 1.f) < 0.7f) ? azar(5.f, 40.f) : azar(40.f, 250.f);
        planActual.push_back({inicio, true});
        planActual.push_back({inicio + largo, false});
    }

    inline void registrarMuerte(float x) {
        intentos++;
        if (x > mejorX + 1.f) {
            mejorX = x;
            mejorPlan = planActual;
            racha = 0;
            log::info("Bot: nuevo mejor avance x={} (intento {})", x, intentos);
        } else {
            racha++;
        }
        if (intentos % 50 == 0) {
            Notification::create(
                "Intento " + std::to_string(intentos) +
                " | mejor avance: " + std::to_string(static_cast<int>(mejorX)),
                NotificationIcon::None)->show();
        }
    }
}

class $modify(BotPlayLayer, PlayLayer) {
    bool init(GJGameLevel* level, bool dontCreateObjects) {
        Bot::borrarTodo();
        return PlayLayer::init(level, dontCreateObjects);
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        if (!Bot::activo()) return;
        Bot::prepararIntento();
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        if (!Bot::activo()) {
            if (Bot::escalaCambiada) {
                Bot::ponerEscala(1.f);
                Bot::escalaCambiada = false;
            }
            return;
        }
        Bot::ponerEscala(Bot::velocidad());
        Bot::escalaCambiada = true;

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

    void onQuit() {
        Bot::ponerEscala(1.f);
        Bot::escalaCambiada = false;
        PlayLayer::onQuit();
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
