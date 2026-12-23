# Benchmark

[Português](#português) | [English](#english)

## Português

Medido em 22/12/2026 em um MiSTer (DE10-Nano) com 5223 jogos e 9190 capas no cartão SD, saída 1080p.

### Durante o jogo

Com o menu fechado, o que o MiSTer Hi acrescenta fica parado: **0,000% do processador** em 50 minutos de registro com 8 cores (Mega Drive, Saturn, TurboGrafx-16, AO486 e 4 de arcade). Os jogos rodam no FPGA. Desde a 1.0-beta5, o MiSTer Hi troca ali só a cor do menu, ao carregar o core; medido antes disso.

### No menu

| O quê | Típico | 95% abaixo de |
|---|---|---|
| Mover o cursor (desenhar) | 3,4 ms | 4,5 ms |
| Carregar uma capa do cartão | 124 ms | 163 ms |
| Mostrar a capa carregada | 7 ms | 9 ms |
| Buscar, a cada letra | 1,8 ms | 7,4 ms |
| Filtrar por gênero | 0,1 ms | 0,2 ms |
| Procurar todos os jogos no cartão, após ligar | 0,7 s | 0,7 s |
| Preparar o filtro, só na primeira vez | 5,2 s | - |

As capas dos jogos vizinhos são carregadas antes, então rolando devagar elas aparecem na hora. Baixar uma capa da internet levou de 0,8 a 2,3 s (4 capas); a primeira imagem de cada console pode levar uns 8 s.

### Memória e espaço

O programa usa cerca de 92 MB no menu, a maior parte com capas já carregadas. Instalado, ocupa cerca de 27 MB no cartão.

### O que não foi medido

- Comparação lado a lado com o programa oficial. O laço principal, que os dois têm, usa um núcleo inteiro o tempo todo e por isso não entra na conta acima.
- Copiar a imagem para a memória de vídeo, que se soma ao tempo de desenhar.
- Jogos em disco USB ou na rede, e outros cartões SD.

## English

Measured on 2026-12-22 on one MiSTer (DE10-Nano) with 5223 games and 9190 covers on the SD card, 1080p output.

### During a game

With the menu closed, what MiSTer Hi adds is asleep: **0.000% of the processor** in 50 minutes of log with 8 cores (Mega Drive, Saturn, TurboGrafx-16, AO486 and 4 arcade ones). Games run in the FPGA. Since 1.0-beta5 MiSTer Hi changes only the colour of the menu there, while the core loads; this was measured before that.

### In the menu

| What | Typical | 95% below |
|---|---|---|
| Move the cursor (drawing) | 3.4 ms | 4.5 ms |
| Load a cover from the card | 124 ms | 163 ms |
| Show the loaded cover | 7 ms | 9 ms |
| Search, for each letter | 1.8 ms | 7.4 ms |
| Filter by genre | 0.1 ms | 0.2 ms |
| Find all games on the card, after switching on | 0.7 s | 0.7 s |
| Prepare the filter, the first time only | 5.2 s | - |

Covers of the games next to the cursor are loaded ahead, so they are there at once when scrolling slowly. Downloading a cover took 0.8 to 2.3 s (4 covers); the first picture of each console may take about 8 s.

### Memory and space

The program takes about 92 MB in the menu, most of it for covers already loaded. Installed, it takes about 27 MB of the card.

### Not measured

- A side by side comparison with the official program. The main loop, which both have, keeps one processor core busy all the time and is therefore left out above.
- Copying the picture to the video memory, which adds to the time for drawing.
- Games on a USB disk or the network, and other SD cards.

### Do it yourself

- [tools/bench.cpp](tools/bench.cpp): the times of the menu. How to build and start it is at the top of the file.
- [tools/fe_log.sh](tools/fe_log.sh) and [tools/log_cpu.awk](tools/log_cpu.awk): record the processor use while you play, and add it up.
