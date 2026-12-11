# Snake em C Puro (Terminal)

Implementação completa do clássico jogo **Snake** desenvolvida em **C padrão (C11)**, sem nenhuma dependência de bibliotecas externas de terceiros.

O projeto foi estruturado com separação clara entre a lógica pura do jogo, a camada de abstração de terminal/sistema operacional, a persistência de dados e o loop principal.

## Funcionalidades

* **Zero dependências externas:** Utiliza apenas a biblioteca padrão C e APIs nativas do sistema operacional (`windows.h`/`conio.h`/`mmsystem.h` no Windows e `termios.h`/`sys/select.h` no Linux/macOS).
* **Movimento contínuo em tempo real:** Leitura de teclado não bloqueante (sem necessidade de pressionar `Enter`).
* **Fila de direção de 2 comandos (Ring Buffer):** Evita perda de curvas rápidas em "U" e impede reversão instantânea de 180°.
* **Dificuldade progressiva:** A velocidade da cobra aumenta gradualmente a cada 20 pontos obtidos.
* **Persistência de recorde (`High Score`):** Salva e carrega a maior pontuação localmente (`snake_highscore.dat`) com escrita segura via arquivo temporário.
* **Preferências salvas:** Música e efeitos ligados/desligados ficam em `snake_settings.dat`, um arquivo de texto com uma opção por linha (`music=1`, `sfx=0`), gravado com a mesma escrita segura. Se o arquivo não existir ou estiver corrompido, o jogo usa o padrão (tudo ligado). Para voltar ao padrão, basta apagar o arquivo.
* **Controles de estado:** Suporte a pausa durante a partida (`P`) e reinício rápido após *Game Over* ou *Vitória* (`R`).
* **Menu inicial centralizado:** Opções *Continuar* (quando há partida em andamento), *Novo jogo*, *Música*, *Efeitos* e *Sair*, sempre centralizadas, inclusive ao redimensionar a janela.
* **Música e efeitos sonoros (Windows):** Um sintetizador próprio gera os sons em tempo real, no estilo chiptune (ondas quadradas e triangulares), sem arquivos de áudio nem bibliotecas de terceiros. São uma música de fundo original em loop e efeitos para comer, pegar vida, perder vida, *Game Over*, vitória e navegar no menu. A música para no fim da partida e recomeça na próxima. Música e efeitos podem ser ligados e desligados no menu ou com as teclas `N` e `B`. A escolha é salva e continua valendo na próxima vez que o jogo abrir. Para jogar sem som, defina a variável `NO_SOUND`. No Linux/macOS o jogo roda normalmente, só que em silêncio, e as opções de som não aparecem no menu.
* **Tela cheia:** O tabuleiro ocupa toda a área visível do terminal. Ao redimensionar a janela, a partida continua de onde estava: obstáculos, vidas e comida fora da nova área são descartados ou reposicionados. Se a janela ficar pequena demais para a cobra, o jogo pausa até ela ser aumentada.
* **Uso de memória no placar:** O placar mostra quanto o próprio jogo alocou (`Mem: 34 KB`): tabuleiro (corpo da cobra + grid), buffer de saída do terminal e buffers de áudio. O valor muda ao redimensionar a janela. Ele não inclui o runtime do C nem o console, que não dependem do jogo. Por isso o Gerenciador de Tarefas mostra um número maior, de alguns MB.

  | Terminal | Tabuleiro | `Mem` |
  | :--- | :--- | ---: |
  | 80×24 | 77×20 | 27 KB |
  | 120×30 | 117×26 | 34 KB |
  | 200×50 | 197×46 | 64 KB |
  | 300×80 | 297×76 | 130 KB |

  Sem som, os valores são 3 KB menores.
* **Tabuleiro colorido:** cobra em verde (cabeça em verde claro), comida em amarelo, vidas em vermelho e obstáculos em cinza. Para jogar sem cores, defina a variável de ambiente `NO_COLOR` (por exemplo, `$env:NO_COLOR=1` no PowerShell ou `NO_COLOR=1 ./snake` no Linux/macOS).
* **Obstáculos (`#`):** Segmentos de 1 a 4 células espalhados pelo mapa (~2,5% da área), sem formar áreas fechadas e longe do caminho imediato da cobra.
* **Vidas (`+`):** A partida começa com 3 vidas (máximo 9), mostradas no placar como número. Ao comer, há 25% de chance de surgir um item de vida extra. Ao bater, a cobra perde uma vida e reaparece num ponto livre, mantendo a pontuação. Ela pisca em vermelho por cerca de 0,8 s no novo lugar (no *Game Over*, no lugar da batida). Sem cores (`NO_COLOR`), a cobra pisca trocando seus símbolos por `x`.

## Arquitetura do Projeto

```text
Snake/
├── snake.h       # Definições de tipos, constantes e assinaturas do núcleo do jogo
├── snake.c       # Lógica pura: movimentação, fila de direção, colisões, obstáculos e vidas
├── platform.h    # Interface multiplataforma para terminal e temporização
├── platform.c    # Implementação nativa (Windows / POSIX) para leitura de teclas e sleep
├── storage.h     # Interface de persistência do recorde e das preferências
├── storage.c     # Leitura e gravação atômica do recorde e das preferências
├── audio.h       # Interface de som: efeitos, música, liga/desliga
├── audio.c       # Sintetizador chiptune + saída waveOut (Windows); silêncio nas outras plataformas
├── main.c        # Loop principal, menu, HUD, renderização colorida e orquestração de entrada
├── Makefile      # Atalhos de build para make (Linux/macOS, ou Windows com make)
├── build.ps1     # Atalhos de build para PowerShell (Windows)
└── tests/
    └── fuzz.c    # Teste automático da lógica do jogo (partidas aleatórias)
```

## Controles

| Tecla | Ação |
| :--- | :--- |
| **`W`** ou **`Seta para Cima`** | Mover para cima |
| **`S`** ou **`Seta para Baixo`** | Mover para baixo |
| **`A`** ou **`Seta para Esquerda`** | Mover para a esquerda |
| **`D`** ou **`Seta para Direita`** | Mover para a direita |
| **`Enter`** ou **`Espaço`** | Confirmar opção do menu |
| **`P`** | Pausar / Retomar o jogo |
| **`M`** | Voltar ao menu (a partida fica pausada) |
| **`N`** | Ligar / desligar a música (Windows) |
| **`B`** | Ligar / desligar os efeitos sonoros (Windows) |
| **`R`** | Reiniciar partida (após Game Over ou Vitória) |
| **`Q`** | Sair do jogo |

## Como Compilar e Executar

Certifique-se de ter um compilador C compatível com C11 instalado (`gcc` ou `clang`). Todos os comandos são executados a partir da raiz do projeto.

### Com os scripts de build (recomendado)

O projeto tem dois scripts com os mesmos alvos. Os dois só recompilam o que mudou: se nenhum `.c`/`.h` foi alterado desde a última compilação, o executável existente é reaproveitado.

| Ação | Windows (PowerShell) | Linux / macOS (`make`) |
| :--- | :--- | :--- |
| Compilar o jogo | `.\build.ps1` | `make` |
| Compilar e rodar o teste | `.\build.ps1 test` | `make test` |
| Compilar (se precisar) e jogar | `.\build.ps1 run` | `make run` |
| Apagar os executáveis | `.\build.ps1 clean` | `make clean` |

**Observações:**

* **Jogo aberto:** o Windows não deixa sobrescrever um executável em uso. Se o `snake.exe` estiver aberto, o `build.ps1` para com a mensagem *"snake.exe esta aberto... Feche-o antes de compilar"* em vez de um erro confuso do compilador.
* **Scripts bloqueados:** se o PowerShell recusar rodar o script por causa da política de execução, rode-o com `powershell -ExecutionPolicy Bypass -File .\build.ps1` ou libere scripts locais uma vez com `Set-ExecutionPolicy -Scope CurrentUser RemoteSigned`.
* **`make` no Windows:** o `Makefile` também funciona no Windows se você tiver um `make` instalado. O MinGW o instala como `mingw32-make`, e o Strawberry Perl também como `gmake`.
* **Outro compilador ou outras flags:** no `make`, use `make CC=clang` ou `make CFLAGS="-std=c11 -O2"`. No `build.ps1`, defina `$env:CC = "clang"` antes de rodar.

### Manualmente

Se preferir não usar os scripts, os comandos equivalentes são:

```powershell
# Windows (MinGW / GCC) - o -lwinmm liga a biblioteca de som do Windows
gcc -std=c11 -Wall -Wextra -Werror -pedantic main.c snake.c platform.c storage.c audio.c -o snake.exe -lwinmm
.\snake.exe
```

```bash
# Linux / macOS
gcc -std=c11 -Wall -Wextra -Werror -pedantic main.c snake.c platform.c storage.c audio.c -o snake
./snake
```

## Testes

O arquivo `tests/fuzz.c` é um teste automático da lógica do jogo (`snake.c`). Ele não depende do terminal: joga 600 partidas em tabuleiros de tamanhos variados, com redimensionamentos aleatórios, usando quatro estratégias de jogador:

| Estratégia | Como joga | O que exercita |
| :--- | :--- | :--- |
| **aleatória** | Vira para direções aleatórias | Colisões, perda de vidas, *Game Over* |
| **gulosa 80%** | Segue a comida em 80% dos passos, no resto joga aleatório | Mistura de crescimento e mortes |
| **gulosa 98%** | Segue a comida quase sempre | Cobras longas (perto de 100 segmentos) |
| **gulosa mini** | Sempre segue a comida, em tabuleiros de até 10×8 | Tabuleiro cheio e vitória |

O jogador guloso prefere a direção que o aproxima da comida, nunca bate se houver alternativa e evita entrar numa região livre menor que a própria cobra.

A verificação completa roda após cada evento (comer, morrer, pegar vida, redimensionar) e a cada 16 passos. Ela confere:

* o grid tem exatamente as células de cobra, obstáculos e vidas que os contadores indicam;
* todo segmento da cobra está dentro do tabuleiro;
* a comida está numa célula livre;
* o número de vidas fica dentro dos limites;
* os obstáculos nunca fecham áreas inalcançáveis;
* `snake_cell_at`, usada para desenhar o tabuleiro, concorda com o grid.

Ao final, o teste também exige uma cobertura mínima: uma cobra de pelo menos 60 segmentos, 2000 comidas na estratégia gulosa 98% e ao menos uma vitória. Assim ele avisa se alguma mudança fizer o teste deixar de exercitar cobras longas.

O teste usa um gerador aleatório próprio com semente fixa, então o resultado é idêntico em qualquer plataforma. Ele leva cerca de 1,5 s. A forma mais simples de rodá-lo é pelos scripts de build:

```powershell
.\build.ps1 test     # Windows (PowerShell)
```

```bash
make test            # Linux / macOS
```

Ou manualmente, a partir da raiz do projeto:

```powershell
# Windows (MinGW / GCC)
gcc -std=c11 -Wall -Wextra -Werror -pedantic -I. tests/fuzz.c snake.c -o tests/fuzz.exe
.\tests\fuzz.exe
```

```bash
# Linux / macOS
gcc -std=c11 -Wall -Wextra -Werror -pedantic -I. tests/fuzz.c snake.c -o tests/fuzz
./tests/fuzz
```

Ao final, o teste imprime uma tabela por estratégia (partidas, passos, comidas, mortes, vidas coletadas, vitórias e maior cobra), os redimensionamentos aceitos e recusados e o número de falhas. O código de saída é `0` se tudo passou e `1` se alguma verificação falhou. Nesse caso, as primeiras falhas aparecem com arquivo, linha e descrição.

## Detalhes Técnicos

* **Representação do corpo:** Buffer circular com complexidade $O(1)$ para avanço da cabeça e crescimento. O buffer é alocado com o tamanho exato do tabuleiro e só é realocado quando a janela muda de tamanho.
* **Grid de ocupação:** Um byte por célula (vazio, cobra, obstáculo, vida) torna as colisões $O(1)$ e a renderização proporcional ao número de células. Num terminal de 200×50, o tabuleiro (corpo + grid) usa cerca de 45 KB, mais o buffer de saída fixo de 16 KB.
* **Gerador pseudoaleatório (LCG):** Gerador congruencial linear embarcado em `snake.c` para posicionamento determinístico e testável da comida.
* **Renderização sem *flicker*:** O cursor volta ao topo (`\033[H`) e o quadro é reescrito por cima do anterior, sem limpar a tela. A saída usa um buffer fixo de 16 KB com bufferização total (`setvbuf`), então o quadro vai para o terminal em poucas escritas grandes, no `fflush` ao final de cada quadro.
* **Sintetizador de som:** Cada som é uma lista de notas (número MIDI + duração). Três vozes são somadas em tempo real: melodia (onda quadrada de 25%), baixo (onda triangular) e efeitos (onda quadrada). Um efeito novo substitui o anterior. A saída é mono, 16 bits, 22.050 Hz, com 3 buffers de cerca de 23 ms (≈ 70 ms de latência, cerca de 3 KB). Uma thread própria reabastece os buffers sempre que a `waveOut` termina de tocar um deles, então o loop do jogo nunca espera pelo áudio. Cada nota tem fade-in e fade-out de poucos milissegundos para evitar estalos, e as frequências são calculadas sem `libm`.
* **Cores sem custo de memória:** `snake.c` só informa o que há em cada célula (`snake_cell_at`), e `main.c` escreve direto no buffer de saída. Um código de cor ANSI só é emitido quando a cor muda em relação à célula anterior. Não existe buffer do tamanho do tabuleiro para o quadro, então o uso de memória da tela não cresce com a janela nem com as cores.