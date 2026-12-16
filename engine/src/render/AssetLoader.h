#pragma once
// Carregamento em segundo plano: imagens (PNG/JPG, texturas de modelos) e modelos 3D (.glb/.gltf/.obj) são lidos e
// decodificados numa thread separada; a thread do OpenGL só envia os pixels prontos para a GPU (GLRenderer).
// Ao começar ou trocar de fase o jogo pede tudo o que a fase usa (EngineApi) e mostra "Carregando… N%" até acabar,
// sem travar a tela. Na Web (sem threads) o mesmo trabalho é feito aos poucos a cada quadro (pump), com limite de tempo.
#include <condition_variable>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "Image.h"

namespace mg {

class AssetLoader {
public:
    static AssetLoader& get();
    ~AssetLoader();

    // Pede imagens e modelos (repetidos e já prontos são ignorados). Começa um novo "lote" se o anterior acabou.
    void request(const std::vector<std::string>& images, const std::vector<std::string>& models);
    // Sem thread: faz o trabalho pendente aqui, por até budgetMs milissegundos. Com thread: não faz nada.
    void pump(float budgetMs);
    // Imagem já decodificada? Entrega (e tira do cache) — quem chama envia para a GPU.
    bool takeImage(const std::string& path, Image& out);
    // Andamento do lote atual (0..1; 1 = nada pendente).
    float progress() const;
    bool busy() const;
    int pending() const;
    // Esvazia a fila e as imagens prontas que ninguém pegou (troca de projeto).
    void clear();
    // Espera a fila acabar (testes e ferramentas). Sem thread, faz tudo aqui.
    void waitIdle();
    // Liga/desliga a thread (testes: comparar com e sem). Padrão: ligada, menos na Web.
    void setThreaded(bool on);
    bool threaded() const { return threaded_; }
    // Estatística: quantas imagens/modelos foram lidos em segundo plano.
    int loadedImages() const { return statImages_; }
    int loadedModels() const { return statModels_; }

private:
    AssetLoader();
    struct Job { std::string path; bool model = false; };
    bool runOne(std::unique_lock<std::mutex>& l);   // tira um trabalho da fila e faz (destrava durante o trabalho)
    void worker();
    void stopThread();

    mutable std::mutex m_;
    std::condition_variable cv_, idleCv_;
    std::deque<Job> queue_;
    std::set<std::string> known_;                   // já pedidos (na fila, em andamento ou prontos)
    std::map<std::string, std::shared_ptr<Image>> ready_;
    size_t readyBytes_ = 0;
    int batchTotal_ = 0, batchDone_ = 0, working_ = 0;
    int statImages_ = 0, statModels_ = 0;
    bool threaded_ = true, quit_ = false;
    std::thread thread_;
};

} // namespace mg
