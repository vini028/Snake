# Snake em C Puro (Terminal)

Implementação completa do clássico jogo **Snake** desenvolvida em **C padrão (C11)**, sem nenhuma dependência de bibliotecas externas de terceiros.

O projeto foi estruturado com separação clara entre a lógica pura do jogo, a camada de abstração de terminal/sistema operacional, a persistência de dados e o loop principal.

## Funcionalidades

* **Zero dependências externas:** Utiliza apenas a biblioteca padrão C e APIs nativas do sistema operacional (`windows.h`/`conio.h` no Windows e `termios.h`/`sys/select.h` no Linux/macOS).
* **Movimento contínuo em tempo real:** Leitura de teclado não bloqueante (sem necessidade de pressionar `Enter`).
* **Fila de direção de 2 comandos (Ring Buffer):** Evita perda de curvas rápidas em "U" e impede reversão instantânea de 180°.
* **Dificuldade progressiva:** A velocidade da cobra aumenta gradualmente a cada 20 pontos obtidos.
* **Persistência de recorde (`High Score`):** Salva e carrega a maior pontuação localmente (`snake_highscore.dat`) com escrita segura via arquivo temporário.
* **Controles de estado:** Suporte a pausa durante a partida (`P`) e reinício rápido após *Game Over* ou *Vitória* (`R`).

## Arquitetura do Projeto

```text
Snake/
├── snake.h       # Definições de tipos, constantes e assinaturas do núcleo do jogo
├── snake.c       # Lógica pura: movimentação, fila de direção, colisões e renderização em buffer
├── platform.h    # Interface multiplataforma para terminal e temporização
├── platform.c    # Implementação nativa (Windows / POSIX) para leitura de teclas e sleep
├── storage.h     # Interface de persistência do recorde
├── storage.c     # Leitura e gravação atômica do arquivo de high score
└── main.c        # Loop principal, HUD, cálculo de velocidade e orquestração de entrada
```

## Controles

| Tecla | Ação |
| :--- | :--- |
| **`W`** ou **`Seta para Cima`** | Mover para cima |
| **`S`** ou **`Seta para Baixo`** | Mover para baixo |
| **`A`** ou **`Seta para Esquerda`** | Mover para a esquerda |
| **`D`** ou **`Seta para Direita`** | Mover para a direita |
| **`P`** | Pausar / Retomar o jogo |
| **`R`** | Reiniciar partida (após Game Over ou Vitória) |
| **`Q`** | Sair do jogo |

## Como Compilar e Executar

Certifique-se de ter um compilador C compatível com C11 instalado (`gcc` ou `clang`).

### Windows (MinGW / GCC)

```powershell
gcc -std=c11 -Wall -Wextra -Werror -pedantic main.c snake.c platform.c storage.c -o snake.exe
.\snake.exe
```

### Linux / macOS

```bash
gcc -std=c11 -Wall -Wextra -Werror -pedantic main.c snake.c platform.c storage.c -o snake
./snake
```

## Detalhes Técnicos

* **Representação do corpo:** Buffer circular (`Point body[SNAKE_MAX_CELLS]`) com complexidade $O(1)$ para avanço da cabeça e crescimento sem realocação dinâmica de memória (`malloc`/`free`).
* **Gerador pseudoaleatório (LCG):** Gerador congruencial linear embarcado em `snake.c` para posicionamento determinístico e testável da comida.
* **Renderização sem *flicker*:** O tabuleiro é montado integralmente em um buffer de caracteres em memória (`snake_render`) e impresso de uma só vez posicionando o cursor via sequências de escape ANSI (`\033[H`).