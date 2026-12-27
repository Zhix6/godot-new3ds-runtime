# PUE 3DS experimental

## Nova rodada de memória com arena de nós

O analisador agora agrupa seus nós em blocos de 4096 bytes. Cada nó
mantém seu destrutor virtual e os blocos são liberados ao destruir o
parser. O teste no PC passou com 300.000 nós mistos, alinhamento e
liberação verificados por ASan e UBSan. O teste do overflow também passou.
O executável ARM32 compilou com sucesso.

No Azahar 2127.1.1, a inicialização completa do pacote original 1.0.15b
terminou a análise do autoload settings e avançou pelos outros autoloads.
Ainda falhou por memória na análise de arena_advanced/historia.gd.
O último registro anterior à falha foi aos 675,309 segundos.
Na falha, used=84029032, arena=90116096, requested=4096 e overflow=0.
O menu completo não foi atingido. Não foi feita transferência ao console.

Também apareceram erros de compilação de scripts de rede em net_link.gd,
coop/mesh.gd e arena_advanced/lobby.gd pela ausência de WebRTCPeerConnection,
WebRTCDataChannel e WebSocketPeer. É necessário resolver os tipos usados
pelos scripts e medir novamente a memória. Pular apenas as GDExtensions
de rede não elimina as dependências desses scripts.

Para repetir o teste offline, crie skip-update.flag ao lado de Game.pck
somente no cartão virtual de teste. Ele pula a consulta do atualizador e
mantém o fluxo original de inicialização. Remova o arquivo para restaurar
a consulta. A execução de teste levou mais de onze minutos até falhar.
As duas tentativas anteriores pararam na consulta de atualização, e
foram encerradas antes da rodada offline. Esta rodada não valida o updater.

## Até onde chegou a versão 1.0.15b

O [teste isolado de menu](../tests/menu/README.md) passou no Godot para
PC e no Azahar 2127.1.1 em modo New 3DS. Ele executa os scripts compilados
`title_screen.gd` e `save_slots_menu.gd` do pacote local. O projeto de
teste controla a transição entre telas. A sequência automática abriu os
slots, moveu o cursor do índice 0 para 1, voltou ao título e reabriu no
índice 0. O primeiro quadro no emulador registrou 58.273.296 bytes de heap
em uso. O arquivo de erros estava vazio. Não houve medição sustentada de FPS.

O início normal no Azahar montou o pacote de 1.509.210.768 bytes e chegou
a `res://scenes/front/boot.tscn`. Durante o carregamento das dependências
do autoload de configurações houve falha ao alocar 68 bytes aos 506,677 s,
com 79.183.240 bytes em uso e arena de 90.132.480 bytes. A última entrada
de script foi `stats/mon.gd`. Ainda falta identificar quais dependências
podem ser carregadas só depois do título e repetir o início normal.
O teste isolado não autoriza substituir a versão do console.

Passaram também os testes de índice compacto (104.260 entradas), fluxo
de tokens (584 scripts, 1.352.129 registros) e overflow. Os marcadores
na RomFS distinguem o jogo do diagnóstico mesmo quando o emulador
omite o caminho do executável.

## Inicialização normal experimental

Abra **PUE 3DS** no Homebrew Launcher. O arquivo deve manter o nome
`/3ds/GodotPUE47/GodotPUE47.3dsx`. O executável de diagnóstico UV usa outra
pasta e não consulta o servidor.

Antes de montar `Game.pck`, o aplicativo consulta via HTTPS o
[índice do launcher](https://pue-launcher.pklyran.workers.dev/indice.json).
Usa a chave pública do launcher para verificar a assinatura, confere o
SHA-256 do manifesto do canal completo e compara o pacote com o registro
local. Com o mesmo conteúdo e tamanho, abre sem reler o pacote inteiro.
Na primeira consulta sem `installed.txt`, a leitura completa do SD pode demorar.

* Uma nova versão inicia o download automaticamente. **B** adia a atualização
  e segue para o pacote instalado. Se a rede falhar, a inicialização também
  continua com a cópia local. Confira o relógio do console se o HTTPS falhar.
* Reserve cerca de 2,6 GiB adicionais para a 1.0.15b. O tamanho varia por
  versão. A próxima execução reutiliza partes completas do mesmo pacote.
  A extração recomeça do início. Não desligue durante a troca dos arquivos.
* O programa lê de volta o arquivo extraído, valida tamanho, cabeçalho e
  SHA-256, guarda a instalação anterior em `Game.pck.backup` e troca os
  arquivos. Se a segunda renomeação falhar, tenta restaurar o anterior.
  Uma falha posterior dentro do jogo não aciona restauração automática.
* **PUE Updater** separado permite verificar ou reinstalar com **A**.
  A atualização cobre apenas o PCK. Mudanças no motor ou no próprio
  executável exigem outra build. Limites atuais incluem PCK 2–4,
  Godot 4 até 4.7 e arquivos menores que 2 GiB.

## Compilação e validação

Execute `bash tools/build-uv.sh /caminho/do/godot` com as dependências do
port, ca-certificates do Ubuntu e portlibs 3DS de curl, Jansson, mbedTLS e
zlib. Os três aplicativos ficam em `dist/3ds/`. O repositório não inclui
o pacote do jogo. O objeto HTTPS exporta apenas `pue_update` para evitar
misturar a ABI de mbedTLS do SDK com a versão interna do Godot.

Para repetir os testes em Linux com libcurl, Jansson, mbedTLS 2.x e zlib:

```sh
tmp=$(mktemp -d)
python3 overlay/platform/3ds/updater/trust.py > "$tmp/trust.h"
gcc -std=gnu11 -Wall -Wextra -Werror -O2 -I"$tmp" updater/test.c -o "$tmp/check" -lmbedcrypto -lcurl -ljansson -lz
"$tmp/check" 04dc9300a2b535c3971defa0ad7117687e98326ce495757616b222be8cb98341
```

O teste consulta o canal ao vivo e exige o hash da 1.0.15b. Para versões
posteriores, forneça o SHA-256 esperado. A consulta validou a edição 46,
60 partes e 1.509.210.768 bytes descompactados. Os testes de instalação
usam dados sintéticos e cobrem interrupção, retomada, integridade, formato
incompatível, restauração, cancelamento e abertura com versão já registrada.

O último dump anterior apontou escrita em endereço zero em
`String::append_utf8` ao ler GDScript. O patch de memória trata falhas de
alocação e compacta os nomes do índice em UTF-8. Para 104.260 entradas,
a economia estimada nos nomes é de 10,85 MiB, sem contar o alocador.
Falta validar no hardware o consumo real, o download por Wi-Fi e a
passagem por `Main::start`. Conferir `/3ds/GodotPUE47/boot-results.log`
após a execução e guardar o ELF correspondente para diagnóstico.

## Inicialização offline da 1.0.15b

No New 3DS XL, a build 71cd77c verificou e montou o PCK. O uso registrado
foi de 27.029.680 bytes após a montagem e 84.575.328 bytes na falha de
alocação, antes do primeiro registro de autoload. O teste seguinte
registra mais etapas em `boot-results.log` e guarda até 128 erros do
Godot em `boot-errors.log`, na mesma pasta do executável.

O runtime ignora as duas extensões de desktop e celular listadas no
pacote, Discord RPC e WebRTC. A opção do Discord mantém a interface
usada pelo menu e reporta que o serviço está indisponível. O
atualizador usa sua própria conexão HTTPS. A campanha e as batalhas
ainda precisam ser validadas no console.

Na build seguinte, os registros de partida e o substituto de
`DiscordPresence` ficam em `overlay/main/main.cpp`, que é a cópia
efetivamente compilada. A tela de abertura do Godot é omitida ao
iniciar o PUE. O relatório mede o tempo acumulado a partir da
consulta de atualização, da montagem do pacote até a cena principal.

O teste de `f7f94f9` registrou 1.687 ms até concluir a consulta,
36.566 ms até montar o pacote e 36.712 ms até carregar o primeiro
autoload. A alocação falhou em `settings.gd`, com cerca de 80,7 MiB
em uso no heap. O ajuste seguinte amplia o buffer de leitura dos
arquivos grandes no SD e libera os objetos de análise de cada
GDScript antes de iniciar a compilação recursiva das dependências.
Os registros de partida distinguem análise, compilação e inicialização
estática. O ganho real e a passagem pelo primeiro autoload precisam de
uma nova execução no 3DS.

O teste da build `1b4026a` chegou ao pacote montado em 16.920 ms,
incluindo 1.657 ms do atualizador. O tempo acumulado anterior era
36.566 ms. Durante o carregamento das dependências de `settings.gd`,
o Godot relatou a ausência de `Color8` e `Image.create` e depois uma
falha ao alocar 25.204 bytes. A última amostra foi aos 92.975 ms.

O patch `godot-slim-parser.patch` reativa essas duas APIs no 3DS,
reserva os metadados de métodos usados pelo editor apenas nas builds
de ferramentas e cria a tabela de enumeração sob demanda. A partida
registra uma amostra a cada 32 etapas de script e aumenta a frequência
acima de 76 MiB em uso. Validar a redução de memória e o resultado do
carregamento pelos novos arquivos `boot-results.log` e `boot-errors.log`.

### Memória na análise de dependências

Na sessão completa da revisão `c62ec90` o pacote foi montado em 17.226 ms.
A última amostra aos 298.304 ms indicou análise de `ui_kit.gd`. Depois,
`CowData<char32_t>::_alloc_exact` falhou ao solicitar 164 bytes, com
78.769.880 bytes ocupados e 90.972.112 na arena. A amostra não identifica
qual script estava ativo na falha. A sessão seguinte parou de registrar
após `settings.gd`. O arquivo de erros de script estava vazio.

O patch `godot-lazy-types.patch` compartilha o tipo inicial imutável e
aloca um tipo próprio quando o analisador escreve no nó. A análise de
dependências reaproveita tokens binários de scripts empacotados já em
memória e evita abrir novamente arquivos de remapeamento em consultas
redundantes. A compilação e a verificação de tipos continuam ativas.

No console, abrir PUE 3DS e aguardar a cena inicial. Procurar a sessão
`lazy types + token reuse` em `/3ds/GodotPUE47/boot-results.log`,
comparar os picos de memória nos mesmos scripts e conferir
`boot-errors.log`. Só considerar a partida validada quando o menu
original aparecer e responder aos controles.

### Dependências da revisão 654bc72 e alocação de emergência

No New 3DS XL a revisão `654bc72` passou pela interface e compilou
scripts de aparência e do Hall da Fama. Isso ainda ocorreu durante a
inicialização. A última amostra aos 507.926 ms indicou `evolution.gd`.
O alocador de vetores de bytes pediu 2.116.824 bytes com 56.094.232
ocupados em uma arena de 90.554.320. O padrão sugere fragmentação.
O log não identifica o recurso responsável.

O perfil 3DS passa a compilar Noise, Ogg, Vorbis e mbedTLS para oferecer
`FastNoiseLite`, `AudioStreamOggVorbis` e `Crypto`. A fonte de entropia
é o serviço PS do console. As bibliotecas do atualizador permanecem
isoladas. A presença das classes não comprova reprodução de áudio.

Se uma nova alocação sem cabeçalho adicional falhar no heap normal,
o runtime pode usar um bloco linear de 256 KiB a 3 MiB por vez,
condicionado à disponibilidade de mais 3 MiB e uma margem de alinhamento.
O teste `python3 tools/test-overflow.py` usa g++ e simula a memória
linear para conferir limites, cópia ao crescer e liberação. Verificar no
hardware a sessão `noise + vorbis + crypto + overflow` e procurar erros
novos após a amostra de 508 segundos da revisão anterior.

### Texturas sob demanda

Na revisão `3e809ed`, o último registro de compilação foi aos 537.339 ms.
Os erros anteriores de Noise, Vorbis e Crypto não voltaram no log.
Os scripts de terreno pediram `AnimatedTexture` e o alocador voltou a
falhar ao solicitar 2.116.824 bytes. Quatro texturas têm dimensões
compatíveis com esse tamanho em RGB8 mais o cabeçalho de 24 bytes.
Essa coincidência não basta para identificar a origem da falha.

O patch `godot-defer-textures.patch` registra a classe legada no 3DS.
Durante o carregamento de recursos 2D ele mantém o caminho, o formato
e as dimensões lógicas de CTEX PNG/WebP sem mipmaps acima de 4.096
pixels. A primeira solicitação de imagem ou RID decodifica o conteúdo
original. Isso pode deslocar uma pausa de carregamento para o primeiro
desenho. A inspeção local de 45.867 cabeçalhos encontrou 39.542
candidatos e nenhum comprimento inválido entre os formatos examinados.

No hardware, verificar a sessão `deferred CTEX + AnimatedTexture`.
Para imagens a partir de 262.144 pixels, procurar `CTEX decode`.
Em caso de OOM, `linear_free` informa a memória linear disponível e
`overflow` indica o tamanho do bloco de emergência em uso.
Verificar também o primeiro desenho de terreno e a resposta do menu.
