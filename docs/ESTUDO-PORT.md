# Estudo de integração para New 3DS XL

## Compatibilidade

O PCK local identificado como PUE 1.0.12 declara Godot 4.7.1, formato 4. O índice contém recursos `.gd`, `.gdc`, `.scn`, `.tscn` e `.ctex`. Não foi identificada uma versão de Pokémon Essentials para RPG Maker XP nesse pacote. O nome do jogo não determina o uso de RGSS. O runtime atual é a camada Godot para 3DS, com PICA200 e Citro2D.

## Revisões examinadas

| Projeto | Commit | Licença e aplicação |
| --- | --- | --- |
| [RMXP3DS](https://github.com/michvllni/rmxp3ds) | `8781764632ff86f28c43ad6c41e83e03d91b2e2e` | GPL-3.0. Conversor RPG Maker XP, testes e documentação. O submódulo runtime aponta para `73ada718`. |
| [MKXP-Z-3DS](https://github.com/michvllni/mkxp-z-3ds) | `73ada718ebbc347f6de2761261c06d672e881185` | GPL-2.0-or-later segundo o README, com condições adicionais para dependências. CRuby 3.1.3 estático para ARM11, RGSS e renderização de Tilemap. |
| [PocketPort Anything](https://github.com/Alexispher/pocketport-anything) | `3c76ef9eb2ea7b2988a618ab5fb16bf0214aee0a` | MIT. Diagnóstico de tempos, memória e recursos, ferramentas de compilação e renderização. |
| [3DS PortKit](https://github.com/sikoGD/3ds-portkit) | `b31fa45997ca64e96f6f53eb404770a6e1cd9bcc` | MIT. Perfil de quadros e inventário de recursos. Auditoria de eventos MV/MZ voltada a RPG Maker. |
| [Citro2D](https://github.com/devkitPro/citro2d) | `147b02aae021da61b1f620446ad2892ecc45411e` | Licença permissiva no arquivo LICENSE. Biblioteca 2D já usada pelo backend. |

## Histórico recente

- RMXP3DS `5a1e354` acrescentou o conversor v1. `8781764` atualizou a configuração Renovate.
- MKXP-Z-3DS `96a045f1` reduziu a resolução de estado por vértice e acrescentou perfil de quadros. `2c085872` corrigiu a liberação de textura em `get_pixel`.
- PocketPort `de1beb9` integrou o pipeline de funções nativas v0.6.0. `3c76ef9` atualizou a documentação.
- PortKit `b31fa45` publicou a versão candidata.
- Citro2D `147b02a` corrigiu a largura de texto e `02f82d0` implementou modos de tintura.

## Avaliação técnica

O RMXP3DS usa o interpretador Ruby e as APIs RGSS de RPG Maker XP. Seu renderizador nativo de mapas e seus eventos seguem as estruturas desse ambiente. O MKXP-Z-3DS implementa essas APIs e inclui adaptações de alocação, threads, fibras e zlib para o ARM11. Seus scripts e batalhas de Essentials v21.1 dependem do ambiente RGSS. Os autores relatam 31,4 e 39,2 FPS em dois mapas no New 3DS. Esses valores não medem o runtime Godot nem a campanha do PUE.

O PUE usa a máquina GDScript, recursos e cenas Godot. O conversor de mapas, as classes RGSS e as rotinas de batalha Ruby não interpretam esses recursos. Portar o motor Ruby adicionaria memória e uma segunda máquina de scripts sem executar GDScript. A compatibilidade dos plugins Godot precisa ser analisada pelas dependências reais do projeto. A existência de arquivos `.gdextension` no índice exige investigação de extensões nativas disponíveis para ARM.

Os dois kits oferecem análise de desempenho independente da engine. Citro2D já participa do Canvas. O runtime atual ainda precisa validar mapas, eventos, batalhas, áudio e as duas telas em execução integrada.

## Integração experimental

`FrameTrace` registra tempos de trabalho da CPU e intervalos entre quadros em `frame-times.csv` ao iniciar a suíte com Y. A gravação é agrupada em 120 amostras. O tempo de trabalho inclui espera do backend e submissão. Não mede o tempo de execução da GPU. A gravação periódica pode causar picos e deve entrar na interpretação.

Os scripts `tools/diagnose-frames.py` e `tools/profile-frames.py` reutilizam os analisadores originais. Para executar com os repositórios auxiliares clonados, passe os diretórios por `--pocketport` e `--portkit`. O orçamento de 30 FPS é 33,33 ms por quadro. Verifique p95, máximo e quantidade de quadros acima do orçamento em cenas comparáveis.

## Validação

O exemplo CSV é sintético. O resultado de compilação e os testes de ferramentas estão registrados no relatório de validação desta branch. A confirmação de 30 FPS exige capturas no console durante navegação, transições e batalhas. Os resultados anteriores da suíte gráfica r4 verificaram seis casos de submissão e decodificação.
