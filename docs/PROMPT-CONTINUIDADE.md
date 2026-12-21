# Prompt para continuar o projeto

Copie o bloco abaixo e abra uma sessão a partir da raiz do repositório.

```text
Continue o runtime nativo do Godot 4.7.1 para New Nintendo 3DS XL. Leia
README.md e docs/PROJETO.md e examine overlay/platform/3ds/.

O Canvas 2D r2 foi validado no hardware. O console carregou o PCK de
formato 4, renderizou dois modelos 3D sólidos e depois mostrou painéis
PNG e WebP ao pressionar A. A revisão corrigida inicia sem o erro de
registro duplicado do renderizador Canvas.

Comece pelo teste UV 3D. Na build atual, o primeiro X usa um buffer
de vértices em memória linear com cores sólidas. A linha "UV test:
previous frame finished" indica que o quadro anterior concluiu. O
segundo X liga a amostragem do PNG. A expectativa é ver o quadriculado
acompanhar as faces dos modelos. A compilação está confirmada. Ainda
precisamos do resultado de cada etapa no New 3DS XL.

Use a observação física mais recente para decidir onde mexer. Se o
primeiro X travar, reduza a cena e confira stride, permutação de
atributos, shader e flush do buffer. Se só o segundo X travar, isole
ligação da textura, amostragem e estado do PICA200, uma mudança por
build. Registre no log a etapa anterior ao envio e a conclusão do
quadro. Use uma pasta de diagnóstico própria no SD.

Compile com tools/build-uv.sh. Confira o cabeçalho 3DSX, o PCK de
formato 4 e o conteúdo do ZIP. Preserve o Canvas r2 como referência.
Registre as diferenças entre compilação, teste no PC e teste físico.
Entregue os controles, o resultado esperado e o log que deve ser
capturado se houver falha.

Quando as texturas 3D forem validadas, avance com cenas originais
para materiais, sprites sobre o mundo, interface, toque, segunda
tela, áudio e desempenho. Use esses resultados para avaliar a
viabilidade do projeto-alvo, cuja meta é jogo offline nativo, com
prioridade para batalhas, diálogos, interiores e eventos.
```
