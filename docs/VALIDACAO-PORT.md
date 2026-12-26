# Validação da integração experimental

## Resultados locais

- A compilação ARM32 `template_release` com devkitPro e SCons terminou com sucesso usando os arquivos de `overlay` desta branch. O processo gerou ELF e 3DSX. O compilador emitiu avisos sobre opções destinadas a C.
- 3DS PortKit passou em 8 testes.
- PocketPort passou em 268 testes, com 1 teste ignorado.
- Os adaptadores dos dois analisadores executaram sobre `tools/frame-example.csv`, um conjunto sintético.
- A leitura do índice do PCK local identificou Godot 4.7.1 e recursos da própria engine.

## Como coletar dados

Compile o runtime com o overlay e execute a suíte gráfica com Y. O trace é gravado em `sdmc:/3ds/GodotUV47r4/frame-times.csv`. Uma nova execução substitui o arquivo. Aguarde pelo menos 120 quadros para o primeiro bloco ser gravado. A suíte encerra ao terminar e grava o restante na saída normal.

Copie o CSV para o computador e execute, ajustando os caminhos dos clones auxiliares.

```sh
python tools/diagnose-frames.py frame-times.csv --pocketport /caminho/pocketport-anything --portkit /caminho/3ds-portkit
```

## Limites e próximos testes

A suíte gráfica mede separadamente as etapas que desenham quadros. O relatório exclui intervalos que atravessam duas etapas. PNG e WebP também têm verificações sem quadros, registradas no log da suíte. O CSV mede tempo de parede do lado da CPU, incluindo esperas e possíveis efeitos da escrita no cartão. Ainda faltam medições de GPU e de desempenho na campanha.

## Inicialização do jogo

Ao abrir `GodotPUE47.3dsx`, o runtime procura o pacote local em `sdmc:/3ds/GodotPUE47/Game.pck`. Use o PCK da sua instalação. O log `boot-results.log` na mesma pasta registra a validação do cabeçalho, a configuração da engine, a inicialização do loop e o retorno do primeiro quadro enviado à GPU. Os botões A, X e Y seguem para o jogo sem acionar a suíte. START + SELECT encerra.

O primeiro quadro enviado pode ser apenas a limpeza da tela. A confirmação de que o menu ou o mapa do jogo apareceu exige observação no console. Este build mantém o driver de áudio Dummy e o renderizador experimental.

No segundo teste com o PCK completo, o log chegou a `GAME header accepted; entering Godot setup`. O endereço da exceção apontou para uma instrução que empilha registradores em `memcpy`, chamado por `compile_regex` do PCRE2. O SP estava em `0x07FFFFF8` e a escrita falhou em `0x07FFFFE8`. O runtime passa a solicitar 1 MiB de pilha para a thread principal, em vez de 32 KiB. O log registra a região de memória do stack para verificar o ajuste no hardware.

O teste seguinte registrou a pilha de 1 MiB. O dump mostrou uma alocação de 68 bytes que falhou em `Dictionary::Dictionary` durante `fill_default_theme`, chamado por `ThemeDB::initialize_theme` em `Main::setup2`. Ao relatar o erro, o Godot tentou alocar um `ScriptBacktrace` e falhou ao construir o objeto. O novo build reserva 16 MiB de heap linear e deixa a libctru atribuir o restante ao heap da aplicação. O log de abertura registra os dois tamanhos. A capacidade gráfica com essa divisão e o carregamento do jogo ainda precisam ser testados no console.

O teste seguinte deve medir navegação, interiores, transições e batalhas no console, com identificação de cena e p95 de tempo de quadro. Validar também a saída pelo menu HOME, dado o travamento relatado anteriormente.

## Leitura de scripts compilados

Na versão 1e09e33, o log registrou a montagem do PCK e a entrada em Main::start. O dump ARM11 apontou para a verificação de índice em GDScriptTokenizerBuffer::set_code_buffer, durante a escrita de um identificador. A causa do vetor vazio ainda está em investigação.

A nova versão usa uma área de 64 caracteres UTF-32 na pilha e reaproveita um vetor com alocação verificada para nomes maiores. Valida comprimentos, trata falhas de redimensionamento e lê diretamente a entrada sem compressão. A reserva de memória linear caiu de 16 para 8 MiB para ampliar o heap de aplicação. A margem para texturas precisa ser verificada no dispositivo.

A compilação ARM32 terminou com sucesso. Um teste isolado do laço de leitura com vetor simulado e sanitizadores passou para nomes com 0, 1, 64, 65, 94, 66 e 9 caracteres, dados truncados, comprimento inválido e falha de alocação. Falta validar o carregamento do jogo no console.
