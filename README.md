# MiSTer Hi (beta)

**[English](#english)** | **[Português](#português)**

---

## English

A new menu for the MiSTer FPGA with artwork and game information. It opens at power on and during games, and keeps the look of the original menu. The official MiSTer program is not modified.

**Features:**

- **Game of the day**: every day a game of your own collection with its cover, its screen, tags, stars and a text about it, in English and Portuguese. There are more than 1,400 games to be drawn, and only the ones you have appear.
- **Synopsis** of more than 4,100 games, in English and Portuguese: press X in a list of games.
- Menus in the colour you choose, also inside the games, and in three sizes: large, medium and small.
- A footer that shows what each button does on every screen.
- Hide the menu to see the wallpaper.
- Continue the last game, random game, and search across every console and arcade.
- Filter by console, genre, year and number of players.
- Favorites, your own collections, and the games you have played most, with the time spent on each.
- Artwork with year, publisher, genre and players. Missing covers can be downloaded for you if you switch that on. As installed, only the two pictures of the game of the day are downloaded, and that can be switched off, too.
- Screenshots from the menu of the game, and a gallery to see them on the TV.
- In English or Portuguese.

### Install

The MiSTer must be online. The download is **31 MB** and takes about **40 MB** on the card, without the covers, which are optional. The installer asks for 50 MB of free space and, should the card fill up during the download, stops without changing anything.

1. Download [mister_hi_install_update.sh](https://raw.githubusercontent.com/thiagonunesdev/Main_MiSTer_Hi/db/mister_hi_install_update.sh) (right click, save link as).
2. Copy it to the `Scripts` folder of the card.
3. On the MiSTer, open **Scripts** and choose **mister_hi_install_update**.
4. At the end the MiSTer restarts by itself and opens MiSTer Hi.

To give up during the download, press **Ctrl+C** on a keyboard: nothing changes on your system.

### Update

Later versions arrive with the Downloader and update_all. To update only MiSTer Hi, open **Scripts** and choose **mister_hi_install_update** again: it downloads only what has changed. The installer restarts the MiSTer at the end; after the Downloader or update_all, turn it off and on. **Settings** shows your version, such as **MiSTer Hi 1.0-beta8.5.2**.

### Performance

With the menu closed, what MiSTer Hi adds does not use the processor. See the [measurements](https://github.com/thiagonunesdev/Main_MiSTer_Hi/blob/frontend/frontend/BENCHMARK.md#english).

### Artwork

Artwork is not included. To download what is missing, open **Settings** in the main menu and set **Download pictures** to **Cover** or **Game screen**. It is off at first. When on, it:

- only downloads the picture of the game the cursor rests on, never the whole collection;
- gets it from the [libretro-thumbnails](https://github.com/libretro-thumbnails) project, the one RetroArch uses, straight from GitHub;
- never replaces a cover of yours;
- only works while the main menu or the list of games is on screen, and stops as soon as you go back to the game or start a script;
- takes about 0.4 MB for each cover and 0.03 MB for each screen, and stops when the card has less than 1 GB free.

To use your own, put them in:

- `covers/<console>/<game name>.png`, such as `covers/SNES/Chrono Trigger (USA).png`. The console is the name of its folder in `games`.
- `covers/Mame/<short name>.png` for arcade, such as `covers/Mame/ffight.png`.

`.jpg` works too. Games without artwork show a photo of the console.

### Manuals

Put the PDF with the name of the game in `docs/<console>/Manuals`, such as `docs/SNES/Manuals/Super Metroid.pdf`. Region and version need not be in the name. The footer of the list shows **X Manual** when there is one: press X and choose **Read the manual**. During the game it is in the menu as **Manual**. Manuals are not part of the installation.

Prefer PDFs with pages in ordinary JPEG. Many scanned manuals use **JPEG 2000**, which the MiSTer reads much more slowly: in our test about 4 seconds for each page, against less than 1 for the same manual in ordinary JPEG. If a PDF is slow, look for another version of it or convert its pages to JPEG on a computer.

### Colour of the menu

In **Settings**, **Appearance**, **Colour of the menus**: the colour is for all menus, also the one of the game. To do this MiSTer Hi changes the colour of the menu in the copy of the core in memory, while it loads. The file of the core on the card is never changed, and with **Original** the core is loaded as it is. The menu of a core that is not recognized keeps its usual colour.

### Buttons in the list of games

| Button | Action |
|---|---|
| A / B | open / back |
| Y | add or remove a favorite |
| X | options of the game: read the manual, collections, favorite, and the text about it when there is one |
| Start | search |
| Select | recent games |
| Left / right | turn the page; hold to jump by letter |
| L / R | change the tab of the main menu: Systems, Library, The Arcade, MiSTer |
| Menu | in the main menu, hide it to see the wallpaper |

During a game, **Main menu** (in the menu of the core) goes back to the main menu. Press OK twice. In **Core**, choose another console: its games come first, as in the main menu, and **Open without a game** starts only the console.

The footer shows the buttons of the screen you are on. In **Filter**, X clears everything and Y only the row of the cursor. In **Screenshots**, X deletes the picture, after asking.

### Games on a hard disk, SSD or the network

They work as in the official menu: USB disks (`games/<console>` on the disk), the network in `/media/network`, and folders in `cifs`. Games from different places appear together in the search, the filter and the lists. Artwork always goes in `covers` on the card.

### Options

In **Settings**, in the main menu: global and core volume, language, start in the main menu or in the last list, download pictures, show the IP address and the free space, style and icons of the top, show icons, striped lists, colour, opacity, size and width of the menu, use on a CRT, buttons of the controllers, keyboard and mouse, space on the card, `MiSTer.ini` file, games on the card or USB, information, and restart. Left and right change the value.

**Picture**, the first section, and part of **Controllers** change options of `MiSTer.ini` without a computer: resolution, sync, fit of the picture, colours, HDR, vibration, turning off idle controllers, names of the buttons and autofire. A new resolution is tried for 15 seconds and the old one comes back by itself if you do not confirm. Only the value you change is written: your comments and the other lines stay as they are, and the file as it was before the first change is kept beside it, as `MiSTer.ini.before_settings`. 1920x1080 is the recommended resolution: above it the menu is drawn with half the lines and columns, and looks less sharp.

Each update writes two lines about the restart in `frontend/updates.txt`, on your card only, to help find the cause if something goes wrong. Nothing is sent.

**Restart**, right below, starts only the menu or the whole system again: left and right choose, A twice confirms.

**Manuals and PDF** opens the PDF, TXT and MD files of the `docs` folder of the card. In a PDF, L and R turn the page, Start zooms in and Select zooms out.

If you choose another `.ini` file without the line `main=frontend/MiSTer_Frontend`, the official menu opens until the MiSTer is turned off.

Collections are text files in `frontend/collections`, one game per line. Play time is kept in `frontend/playtime.txt`.

### The Arcade (first test)

**The Arcade** is the community tab: it has a weekly game with a ranking, your records and friends with chat. This test has **50 places**.

1. Open the tab and point your phone at the QR code.
2. Create your account on the phone. The TV logs in by itself.

**Weekly game.** Everybody plays the same game with the same settings for seven days, as often as they like, and the best score counts. The first one is **DoDonPachi (World, 1997 2-5 Master Ver.)**: you need this version of the game on your MiSTer. The champion wins the frame of the game for the avatar.

**My records.** The weekly games you have played, with your place. You can play a past one again, without a ranking.

**Friends.** Add them by user name: the names appear while you type. Friends can chat and see what the other is playing now. To hide that, choose **Appear offline** in your account.

What you should know:

- It is optional. Nothing is sent before you open the tab.
- The server is a small one run by the author, only for this test, and can be offline at times. Accounts may be deleted when the test ends.
- It keeps your user name, e-mail, avatar and a scrambled form of your password. Use a password that you do not use anywhere else.
- It also keeps your scores, your friends and your chat. Of each chat it keeps the last 200 lines, for up to 60 days, as plain text: the person who runs the server could read them. Do not write anything secret.
- Other players can find your user name and avatar in the search for friends and in the ranking.
- After you log in, the menu tells the server which game you open, for your friends to see. While you appear offline it does not.
- To delete your account and everything in it, open [comunidade.tail015459.ts.net](https://comunidade.tail015459.ts.net) and choose **Delete my account**. The copies of the server forget it within seven days.
- The program of this tab, `frontend/community/community`, is separate from the menu and its source code is not published. Without that file the tab does not appear.

### Uninstall

In **Scripts**, choose **mister_hi_uninstall**. It asks whether to delete the downloaded pictures too, and then your collections and play times. Favorites, screenshots, saves and artwork of your own are never deleted. The official menu comes back. If the menu does not open, delete the line `main=frontend/MiSTer_Frontend` from `MiSTer.ini` on a computer. The options of `MiSTer.ini` that you changed in **Settings** stay as you left them.

### Limits of this version

- Made for TVs over HDMI. On a CRT the official menu opens. **Settings** has the option **Use on a CRT**, which has not been tested yet.
- Only `MiSTer.ini` is set up. If you use other `MiSTer_*.ini` files, add the same `main=` line to them.
- The filter only finds games with information. In Portuguese, the menus of cores are translated when the name of the option is known. The rest stays in English.
- Game information covers arcade, SNES, Mega Drive, NES, N64, PlayStation, Master System, Game Gear, PC Engine, Game Boy, Game Boy Advance, Atari, Neo Geo and others. Also Saturn, Mega-CD and 3DO. Not every game has all of it.

Found a problem? Open an [issue](https://github.com/thiagonunesdev/Main_MiSTer_Hi/issues) with your controller, the core and what you did.

---

## Português

Um menu novo para o MiSTer FPGA, com capas e informações dos jogos. Abre ao ligar e também durante o jogo, com o visual do menu original. O programa oficial do MiSTer não é alterado.

**O que tem:**

- **Jogo do dia**: a cada dia, um jogo da sua coleção com a capa e a tela do jogo, etiquetas, estrelas e um texto sobre ele, em português e inglês. Há mais de 1.400 jogos para sortear, e só aparecem os que você tem.
- **Sinopse** de mais de 4.100 jogos, em português e inglês: aperte X em uma lista de jogos.
- Menu com a cor que você escolher, também dentro dos jogos, e em três tamanhos: grande, médio e pequeno.
- Rodapé que mostra o que cada botão faz em cada tela.
- Menu que se esconde para mostrar o papel de parede.
- Continuar o último jogo, jogo aleatório e busca em todos os consoles e no arcade.
- Filtro por console, gênero, ano e número de jogadores.
- Favoritos, coleções criadas por você e lista dos mais jogados, com o tempo de cada jogo.
- Capas com ano, produtora, gênero e jogadores. As que faltam podem ser baixadas sozinhas, se você ligar a opção. De fábrica, só as duas imagens do jogo do dia são baixadas, e isso também pode ser desligado.
- Screenshot pelo menu do jogo e galeria para ver as imagens na TV.
- Em português ou inglês.

### Instalar

O MiSTer precisa estar na internet. O download tem **31 MB** e ocupa cerca de **40 MB** no cartão, sem contar as capas, que são opcionais. O instalador pede 50 MB livres e, se o espaço acabar no meio do download, para sem mudar nada.

1. Baixe [mister_hi_install_update.sh](https://raw.githubusercontent.com/thiagonunesdev/Main_MiSTer_Hi/db/mister_hi_install_update.sh) (botão direito, salvar link como).
2. Copie o arquivo para a pasta `Scripts` do cartão.
3. No MiSTer, abra **Scripts** e escolha **mister_hi_install_update**.
4. No fim, o MiSTer reinicia sozinho e já abre no MiSTer Hi.

Para desistir durante o download, aperte **Ctrl+C** no teclado: nada muda no seu sistema.

### Atualizar

As próximas versões chegam pelo Downloader e pelo update_all, junto com o resto. Para atualizar só o MiSTer Hi, abra **Scripts** e escolha **mister_hi_install_update** de novo: ele baixa apenas o que mudou. O instalador reinicia o MiSTer no fim; depois do Downloader ou do update_all, desligue e ligue. A sua versão aparece em **Configurações**, por exemplo **MiSTer Hi 1.0-beta8.5.2**.

### Desempenho

Com o menu fechado, o que o MiSTer Hi acrescenta não usa o processador. Veja as [medições](https://github.com/thiagonunesdev/Main_MiSTer_Hi/blob/frontend/frontend/BENCHMARK.md#português).

### Capas

As capas não vêm no pacote. Para baixar as que faltam, abra **Configurações** no menu principal e, em **Baixar imagens**, escolha **Capa** ou **Tela do jogo**. A opção vem desligada. Ligada, ela:

- baixa só a imagem do jogo em que o cursor parou, nunca a coleção inteira;
- busca no projeto [libretro-thumbnails](https://github.com/libretro-thumbnails), o mesmo do RetroArch, direto do GitHub;
- nunca troca uma capa sua;
- só trabalha com o menu principal ou a lista de jogos na tela, e para assim que você volta ao jogo ou abre um script;
- usa cerca de 0,4 MB por capa ou 0,03 MB por tela, e para quando o cartão tem menos de 1 GB livre.

Para usar as suas, coloque em:

- `covers/<console>/<nome do jogo>.png`, por exemplo `covers/SNES/Chrono Trigger (USA).png`. O nome do console é o da pasta em `games`.
- `covers/Mame/<nome curto>.png` para o arcade, por exemplo `covers/Mame/ffight.png`.

`.jpg` também serve. Sem capa, aparece a foto do console.

### Manuais

Coloque o PDF com o nome do jogo em `docs/<console>/Manuals`, por exemplo `docs/SNES/Manuals/Super Metroid.pdf`. Região e versão não precisam estar no nome. O rodapé da lista mostra **X Manual** quando há um: aperte X e escolha **Ler o manual**. Durante o jogo ele aparece no menu como **Manual**. Os manuais não vêm na instalação.

Prefira PDF com as páginas em JPEG comum. Muitos manuais digitalizados usam **JPEG 2000**, que o MiSTer lê bem mais devagar: no nosso teste, uns 4 segundos por página, contra menos de 1 no mesmo manual em JPEG comum. Se um PDF demorar, procure outra versão dele ou converta as páginas para JPEG no computador.

### Cor do menu

Em **Configurações**, **Aparência**, **Cor dos menus**: a cor vale para todos os menus, também o do jogo. Para isso o MiSTer Hi troca a cor do menu no core que está na memória, na hora de carregar. O arquivo do core no cartão nunca é alterado, e com **Original** o core é carregado como está. Se um core não for reconhecido, o menu dele fica com a cor de sempre.

### Botões na lista de jogos

| Botão | Faz |
|---|---|
| A / B | abrir / voltar |
| Y | marcar ou desmarcar favorito |
| X | opções do jogo: ler o manual, coleções, favorito, e o texto sobre ele quando houver |
| Start | buscar |
| Select | jogos recentes |
| Esquerda / direita | virar a página; segurando, pular de letra em letra |
| L / R | trocar de aba no menu principal: Sistemas, Biblioteca, Fliperama, MiSTer |
| Menu | no menu principal, esconder o menu para ver o papel de parede |

Durante o jogo, **Main menu** (no menu do core) volta ao menu principal. Aperte OK duas vezes. Em **Core**, escolha outro console: os jogos dele aparecem antes, como no menu principal, e **Abrir sem jogo** abre só o console.

O rodapé mostra os botões da tela em que você está. No **Filtrar**, X limpa tudo e Y limpa só a linha do cursor. Nas **Capturas de tela**, X apaga a imagem, depois de confirmar.

### Jogos em HD, SSD ou rede

Funcionam como no menu oficial: discos USB (`games/<console>` no disco), rede em `/media/network` e pastas em `cifs`. Jogos de lugares diferentes aparecem juntos na busca, nos filtros e nas listas. As capas ficam sempre em `covers`, no cartão.

### Opções

Em **Configurações**, no menu principal: volume geral e do core, idioma, começar no menu ou na última lista, baixar imagens, mostrar o endereço IP e o espaço livre, estilo e ícones do topo, mostrar ícones, listas zebradas, cor, opacidade, tamanho e largura do menu, usar na TV de tubo, botões dos controles, teclado e mouse, espaço do cartão, arquivo `MiSTer.ini`, jogos no cartão ou USB, informações, e reiniciar. Esquerda e direita mudam o valor.

**Imagem**, a primeira seção, e parte de **Controles** mudam opções do `MiSTer.ini` sem precisar do computador: resolução, sincronia, ajuste da imagem, cores, HDR, vibração, desligar controles parados, nomes dos botões e autofire. Uma resolução nova é testada por 15 segundos, e a antiga volta sozinha se você não confirmar. Só o valor que você muda é gravado: os seus comentários e as outras linhas ficam como estão, e o arquivo de antes da primeira mudança fica guardado ao lado, como `MiSTer.ini.before_settings`. 1920x1080 é a resolução recomendada: acima dela o menu é desenhado com metade das linhas e colunas e fica menos nítido.

Cada atualização grava duas linhas sobre o reinício em `frontend/updates.txt`, só no seu cartão, para ajudar a achar a causa se algo der errado. Nada é enviado.

**Reiniciar**, logo abaixo, reinicia só o menu ou o sistema todo: esquerda e direita escolhem, A duas vezes confirma.

**Manuais e PDF** abre os arquivos PDF, TXT e MD da pasta `docs` do cartão. No PDF, L e R trocam de página, Start aproxima e Select afasta.

Se você escolher outro arquivo `.ini` que não tenha a linha `main=frontend/MiSTer_Frontend`, abre o menu oficial até o MiSTer ser desligado.

As coleções são arquivos de texto em `frontend/collections`, com um jogo por linha. O tempo de jogo fica em `frontend/playtime.txt`.

### Fliperama (primeiro teste)

O **Fliperama** é a aba da comunidade: tem o jogo da semana com ranking, os seus recordes e amigos com chat. Este teste tem **50 vagas**.

1. Abra a aba e aponte o celular para o QR code.
2. Crie a conta no celular. A TV entra sozinha.

**Jogo da semana.** Todo mundo joga o mesmo jogo, com as mesmas configurações, durante sete dias. Dá para jogar quantas vezes quiser, e vale a melhor pontuação. O primeiro é **DoDonPachi (World, 1997 2-5 Master Ver.)**: você precisa ter essa versão do jogo no seu MiSTer. O campeão ganha a moldura do jogo para o avatar.

**Meus recordes.** Os jogos da semana que você já jogou, com a sua posição. Dá para jogar de novo um jogo antigo, sem valer para o ranking.

**Amigos.** Adicione pelo nome de usuário: os nomes aparecem enquanto você digita. Amigos podem conversar e ver o que o outro está jogando agora. Para esconder isso, escolha **Aparecer offline** na sua conta.

O que você precisa saber:

- É opcional. Nada é enviado antes de você abrir a aba.
- O servidor é pequeno, mantido pelo autor só para este teste, e pode ficar fora do ar. As contas podem ser apagadas no fim do teste.
- Ele guarda o nome de usuário, o e-mail, o avatar e uma forma embaralhada da senha. Use uma senha que você não use em nenhum outro lugar.
- Ele também guarda as suas pontuações, os seus amigos e o chat. De cada conversa ficam as últimas 200 linhas, por até 60 dias, em texto comum: quem cuida do servidor conseguiria ler. Não escreva nada secreto.
- Outros jogadores podem encontrar o seu nome de usuário e o avatar na busca de amigos e no ranking.
- Depois que você entra na conta, o menu avisa ao servidor qual jogo você abre, para os seus amigos verem. Com **Aparecer offline** ligado, não avisa.
- Para apagar a conta e tudo o que há nela, abra [comunidade.tail015459.ts.net](https://comunidade.tail015459.ts.net) e escolha **Apagar minha conta**. As cópias do servidor esquecem tudo em até sete dias.
- O programa dessa aba, `frontend/community/community`, é separado do menu, e o código dele não é publicado. Sem esse arquivo, a aba não aparece.

### Desinstalar

Em **Scripts**, escolha **mister_hi_uninstall**. Ele pergunta se você quer apagar também as imagens baixadas, e depois as coleções e os tempos de jogo. Favoritos, screenshots, saves e as capas que você colocou nunca são apagados. O menu oficial volta. Se o menu não abrir, apague no computador a linha `main=frontend/MiSTer_Frontend` do arquivo `MiSTer.ini`. As opções do `MiSTer.ini` que você mudou em **Configurações** ficam como você deixou.

### Limites desta versão

- Feito para TV por HDMI. Em TV de tubo (CRT) abre o menu oficial. Em **Configurações** há a opção **Usar na TV de tubo**, que ainda não foi testada.
- Só o `MiSTer.ini` é configurado. Quem usa outros arquivos `MiSTer_*.ini` precisa repetir neles a linha `main=`.
- O filtro só encontra jogos com informações. Os menus dos cores são traduzidos quando o nome da opção é conhecido; o resto continua em inglês.
- As informações dos jogos cobrem arcade, SNES, Mega Drive, NES, N64, PlayStation, Master System, Game Gear, PC Engine, Game Boy, Game Boy Advance, Atari, Neo Geo e outros. Também Saturn, Mega-CD e 3DO. Nem todo jogo tem todas.

O que vem de outros projetos está em `frontend/licences.txt`.

Achou um problema? Abra uma [issue](https://github.com/thiagonunesdev/Main_MiSTer_Hi/issues) com o modelo do controle, o core e o que você fez.

---

## Credits and licenses

- Based on [Main_MiSTer](https://github.com/MiSTer-devel/Main_MiSTer), GPL-3.0. Source code: branch [`frontend`](https://github.com/thiagonunesdev/Main_MiSTer_Hi/tree/frontend).
- Game information: [libretro database](https://github.com/libretro/libretro-database), CC BY-SA 4.0, converted to another format. What it lacks: [Wikidata](https://www.wikidata.org), CC0. Genre and players of Neo Geo games: driver list of [FBNeo](https://github.com/finalburnneo/FBNeo).
- Texts about games, their stars and part of the games of the day: [LaunchBox Games Database](https://gamesdb.launchbox-app.com), used with their permission. The Portuguese ones were translated by a program and may have mistakes.
- Downloaded pictures: [libretro-thumbnails](https://github.com/libretro-thumbnails). They belong to the publishers of the games and are not part of this package.
- Console photos: Evan-Amos, Wikimedia Commons, public domain or CC BY-SA 3.0. See [LICENSE.txt](files/frontend/systems/LICENSE.txt).
- Where the colour of the menu is in a core: data of [Project Mistral](https://github.com/Ravenslofty/mistral), BSD 3-Clause. Small letters: [Spleen](https://github.com/fcambus/spleen), BSD 2-Clause. Their licences are in `frontend/licences.txt`.
- The cat in the logo: MiSTer-kun, the mascot drawn by HeWhoisRed for the MiSTer FPGA Project ([source and terms](https://github.com/baxysquare/mister_kun)).
- List of consoles: [mrext](https://github.com/wizzomafizzo/mrext), GPL-3.0.

MiSTer Hi is a community project, not an official MiSTer one.
