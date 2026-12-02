package com.motorgrafico.editor;

import java.util.LinkedHashMap;
import java.util.Map;

/** Textos de ajuda do editor, em linguagem simples (sem termos de programação). */
final class HelpTexts {
    private HelpTexts() {}

    static final String START =
            "1. Toque em \"＋ Criar novo jogo\" e escolha um modelo (Plataforma, Aventura, Mundo 3D...).\n\n"
            + "2. O jogo abre no editor. Toque em ▶ Jogar para experimentar na hora; ■ Parar volta a editar.\n\n"
            + "3. Mude o que quiser: pinte o chão com 🖌 Pintar, coloque personagens e moedas com ➕ Colocar, "
            + "arraste objetos com 👆 Selecionar.\n\n"
            + "4. Seu trabalho é salvo sozinho. Quando terminar, use 📦 Publicar → Exportar APK para instalar o jogo "
            + "em qualquer celular.\n\n"
            + "Dica: dois dedos aproximam/afastam o mapa (pinça) e movem a visão. Errou? Toque em ↶ Desfazer.";

    /** Explicação de cada ferramenta (toque longo no botão da ferramenta). */
    static final Map<String, String[]> TOOLS = new LinkedHashMap<>();

    static {
        TOOLS.put("select", new String[]{"👆", "Selecionar",
                "Toque num objeto para escolhê-lo e arraste para mudar de lugar. As opções dele (copiar, excluir, "
                        + "ajustes) aparecem no painel da direita. Arrastar no vazio move a visão.",
                "Toque num objeto para escolher; arraste para mover."});
        TOOLS.put("paint", new String[]{"🖌", "Pintar",
                "Escolha um bloco (tile) na paleta da direita e arraste o dedo no mapa para desenhar o chão, paredes "
                        + "e o cenário. O tamanho do pincel fica no painel.",
                "Escolha um bloco na paleta (direita) e arraste no mapa."});
        TOOLS.put("rect", new String[]{"▭", "Retângulo",
                "Escolha um bloco e arraste no mapa: um retângulo inteiro é preenchido quando você solta o dedo. "
                        + "Ótimo para chãos e paredes grandes.",
                "Arraste no mapa: o retângulo é pintado ao soltar."});
        TOOLS.put("fill", new String[]{"🪣", "Balde",
                "Escolha um bloco e toque numa área do mapa: toda a região igual e ligada é pintada de uma vez.",
                "Toque numa área para pintá-la inteira."});
        TOOLS.put("pick", new String[]{"💧", "Conta-gotas",
                "Toque num bloco já pintado no mapa para usar o mesmo bloco. A ferramenta volta sozinha para Pintar.",
                "Toque num bloco do mapa para copiá-lo."});
        TOOLS.put("erase", new String[]{"🧽", "Apagar",
                "Arraste sobre os blocos da camada escolhida para apagar, ou toque num objeto para removê-lo. "
                        + "Errou? ↶ Desfazer.",
                "Arraste para apagar blocos; toque num objeto para removê-lo."});
        TOOLS.put("place", new String[]{"➕", "Colocar",
                "Escolha um objeto na lista da direita (herói, inimigo, moeda...) e toque no mapa para colocá-lo. "
                        + "Continue arrastando para ajustar a posição.",
                "Escolha um objeto na lista e toque no mapa."});
        TOOLS.put("path", new String[]{"〰", "Caminho",
                "Desenhe caminhos de patrulha tocando no mapa. Depois dê a um inimigo ou plataforma o comportamento "
                        + "\"Seguir caminho\".",
                "Toque no mapa para adicionar pontos ao caminho."});
        TOOLS.put("sculpt", new String[]{"⛰", "Relevo",
                "Fases 3D: arraste para criar morros e vales no chão. Funciona melhor com \"Ver em 3D\" ligado.",
                "Arraste para subir/descer o chão (fases 3D)."});
        TOOLS.put("pan", new String[]{"✋", "Mover visão",
                "Arraste com um dedo para passear pelo mapa sem mexer em nada. Pinça (dois dedos) aproxima e afasta.",
                "Arraste para passear pelo mapa."});
    }

    /** Guia rápido: receitas passo a passo para as dúvidas mais comuns. */
    static final Map<String, String> RECIPES = new LinkedHashMap<>();

    static {
        RECIPES.put("🧍 Trocar o desenho do personagem",
                "1. 🎨 Arte → Imagens (sprites): importe a imagem do personagem (PNG). Se ela tiver vários quadros, "
                        + "toque em \"Detectar quadros\".\n"
                        + "2. 🎮 Jogo → Personagens e objetos: escolha o herói e troque a imagem.\n"
                        + "3. Em Animações você escolhe os quadros de andar, pular e atacar.");
        RECIPES.put("👾 Criar um inimigo",
                "1. 🎮 Jogo → Personagens e objetos → \"+ Novo a partir de modelo…\" → \"Inimigo\". Ele já patrulha, persegue e causa dano.\n"
                        + "2. Escolha a imagem dele.\n"
                        + "3. Ferramenta ➕ Colocar: toque no mapa onde ele deve aparecer.");
        RECIPES.put("🪙 Moeda que soma pontos",
                "1. Personagens e objetos → \"+ Novo a partir de modelo…\" → \"Coletável\".\n"
                        + "2. 🎮 Jogo → Regras: Nova regra → QUANDO \"A tocar em B\" (herói e moeda) → ENTÃO "
                        + "\"Adicionar item ao inventário\" e \"Remover objeto\" (o outro).\n"
                        + "3. No HUD (🎮 Jogo → Tela do jogo) mostre o contador de moedas.");
        RECIPES.put("🚩 Passar para a próxima fase",
                "1. 🎮 Jogo → Fases: crie a nova fase.\n"
                        + "2. Coloque uma bandeira no fim da fase 1.\n"
                        + "3. Regras: QUANDO \"A tocar em B\" (herói e bandeira) → ENTÃO \"Ir para a fase\" (escolha a nova).");
        RECIPES.put("💬 Fazer um personagem conversar",
                "1. 🎮 Jogo → Diálogos: escreva as falas (e escolhas, se quiser).\n"
                        + "2. Regras: QUANDO \"A tocar em B\" (herói e personagem) → ENTÃO \"Mostrar diálogo\".");
        RECIPES.put("🔊 Colocar música e sons",
                "1. 🎨 Arte → Sons: importe arquivos de áudio ou crie efeitos no gerador (sem arquivo).\n"
                        + "2. A música de cada fase fica em 🎮 Jogo → Fases.\n"
                        + "3. Para tocar um som num momento, use a ação \"Tocar som\" numa regra.");
        RECIPES.put("📱 Instalar o jogo no celular",
                "📦 Publicar → Exportar APK: escolha o nome e o ícone. O app gera o instalador do seu jogo, que você pode "
                        + "instalar ou enviar para os amigos. Não precisa de computador.");
        RECIPES.put("🐢 O jogo está lento",
                "• No editor, ⚙ Qualidade: escolha \"baixa\" ou \"média\" (sombras e reflexos pesam em aparelhos simples).\n"
                        + "• Menos luzes ao mesmo tempo na tela e fases menores ajudam.\n"
                        + "• \"FPS ao jogar\" (opções avançadas) mostra quantos quadros por segundo o jogo está fazendo.");
    }
}
