# Prompt para continuar o projeto

Copie o bloco abaixo e abra uma sessão a partir da raiz do repositório.

```text
Continue o runtime nativo do Godot 4.7.1 para New Nintendo 3DS XL. Leia
README.md e docs/PROJETO.md e examine overlay/platform/3ds/.

O Canvas 2D r2 foi validado no hardware. O console carregou o PCK de
formato 4, renderizou dois modelos 3D sólidos e depois mostrou painéis
PNG e WebP ao pressionar A. A revisão corrigida inicia sem o erro de
registro duplicado do renderizador Canvas.

O UV 3D validou o buffer e mostrou o quadriculado nos dois modelos no New 3DS XL. O usuário relatou travamento em Fechando software. Comece verificando a saída do UV 3D r4 com Y (todos os casos registrados e saída automática) e HOME > Fechar em sessões separadas. A r2 encerra a fila da GPU sem aguardar novos VBlanks. Use 3ds/GodotUV47r4/test-results.log para localizar qualquer bloqueio restante. Registre novos casos em probe_cases para incluir cada um na execução por Y.

Compile com tools/build-uv.sh. Confira o cabeçalho 3DSX, o PCK de
formato 4 e o conteúdo do ZIP. Preserve o Canvas r2 como referência.
Registre as diferenças entre compilação, teste no PC e teste físico.
Entregue os controles, o resultado esperado e o log que deve ser
capturado se houver falha.

No próximo teste, abra o PCK local do PUE 1.0.12 em uma build separada da
suíte. Registre montagem, cena inicial, primeiro quadro e memória.
Use cenas originais para isolar incompatibilidades de materiais,
sprites, interface, toque, segunda tela, áudio e desempenho. A meta
é avaliar a execução offline nativa, com prioridade para batalhas,
diálogos, interiores e eventos.
```
