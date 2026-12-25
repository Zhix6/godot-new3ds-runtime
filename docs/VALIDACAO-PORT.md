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

A compilação e os testes locais não confirmam funcionamento no console. A suíte gráfica não executa a campanha completa. O trace atual agrega a suíte sob um único nome de cena e mede tempo de parede do lado da CPU, incluindo esperas. O custo da escrita pode aparecer nos intervalos. Ainda faltam marcadores por cena e medições da GPU. Não há resultado de 30 FPS confirmado para a campanha.

O teste seguinte deve medir navegação, interiores, transições e batalhas no console, com identificação de cena e p95 de tempo de quadro. Validar também a saída pelo menu HOME, dado o travamento relatado anteriormente.
