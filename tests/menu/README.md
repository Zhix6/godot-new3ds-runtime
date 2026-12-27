# Teste isolado do menu no Azahar

O executável de teste usa os scripts de título e seleção de arquivos do
PCK local. Carrega o pacote depois de iniciar um projeto mínimo. O fluxo
normal de inicialização continua no executável GodotPUE47. Esse teste
não valida a campanha, os dados salvos, o áudio nem o atualizador.

1. Compile o runtime com `tools/build-uv.sh`. Use um cartão virtual
   separado no Azahar em modo New 3DS. Crie `3ds/GodotPUE47` nele e
   coloque uma cópia local do pacote original como `Game.pck`.
2. Na pasta deste teste, execute `python3 pack.py /caminho/Menu.pck`.
   Defina `PUE_TEST_PACK` com o caminho absoluto de Game.pck,
   `PUE_TEST_LOG` com o destino local do log e `PUE_BAKE_SKY` com o
   caminho absoluto de `menu_sky.png` ao lado de Menu.pck.
   Execute Godot 4.7.1 com `--main-pack /caminho/Menu.pck` em modo gráfico.
   Isso renderiza o fundo a partir dos shaders locais e encerra o processo.
3. Remova a variável `PUE_BAKE_SKY`. Gere o pacote de teste com
   `python3 pack.py /caminho/Menu.pck /caminho/Game.pck`. A segunda
   passagem incorpora o céu e adapta o HUD local para omitir os dois
   botões de redes sociais. Mantenha o pacote e a imagem fora do Git.
4. Execute o mesmo comando do Godot com os parâmetros adicionais
   `--headless --fixed-fps 30 --quit-after 540`. Confira o log.
5. Copie Menu.pck ao lado de Game.pck no cartão virtual. Usando
   o ELF do runtime e seu SMDH, gere um 3DSX separado com uma pasta
   RomFS que contenha apenas um arquivo chamado `menu.flag`.

```sh
mkdir -p menu-romfs
printf 'TEST\n' > menu-romfs/menu.flag
3dsxtool --romfs=menu-romfs --smdh="$elf.smdh" "$elf" GodotMenuCheck.3dsx
```

Abra GodotMenuCheck.3dsx no Azahar. Deixe a sequência automática
terminar sem tocar nos botões. Rode `python3 verify.py /caminho/3ds/GodotPUE47`
e confira visualmente a tela. O teste injeta A, baixo, B e A.
Uma entrada manual de controle interrompe a sequência. Os slots estão
vazios e a confirmação apenas registra a escolha. As classes auxiliares
fornecem os controles, o estado vazio e o áudio silencioso. O fundo e as
poses são estáticos e os painéis usam retângulos simples no Citro2D.
