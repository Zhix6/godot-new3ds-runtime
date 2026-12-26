# Godot 4.7.1 para New Nintendo 3DS

Runtime experimental do Godot para executar projetos diretamente no New Nintendo 3DS XL com o Homebrew Launcher. A motivação é avaliar a viabilidade de rodar o PUE offline no próprio console. Os executáveis deste repositório são diagnósticos do motor com cenas originais de teste. O jogo completo ainda não está disponível para 3DS.

- [PUE 3DS experimental e atualização automática pelo Wi-Fi](docs/ATUALIZACAO.md)
- [Estado do projeto, compilação e próximos passos](docs/PROJETO.md)
- [Prompt para continuar o desenvolvimento](docs/PROMPT-CONTINUIDADE.md)
- [Builds para o cartão SD](https://github.com/Zhix6/godot-new3ds-runtime/releases/tag/testes-3ds-v0.1.3)

## Testar no console

1. Comece pelo **Canvas 2D r2**, validado no New 3DS XL. Extraia o ZIP na raiz do cartão SD e abra **Godot 4.7.1 Canvas r2** no Homebrew Launcher. O cubo e o prisma aparecem na inicialização. Pressione **A** para ver o PNG quadriculado e o WebP.
2. Para repetir o teste de texturas 3D e validar a saída, extraia o ZIP **UV 3D r4** na raiz do SD e abra **Godot 4.7.1 UV 3D r4**. Pressione **Y** na abertura para rodar todos os testes registrados e iniciar a saída automaticamente. Consulte o relatório no SD em `3ds/GodotUV47r4/test-results.log`. Para rodar manualmente, pressione **X** uma vez para testar o buffer com cores sólidas. Espere `UV test: previous frame finished` e pressione **X** outra vez para ativar a textura. Registre a imagem e a última linha na tela inferior se o console travar.
3. Teste a saída com **START + SELECT**. Abra novamente e teste **HOME > Fechar**.

As duas builds ficam em pastas próprias em `3ds/`. O código em `overlay/` corresponde ao teste UV 3D. O runtime incorpora a mesma cena de diagnóstico distribuída no `Game.pck` dos ZIPs.

## Origem

O motor parte da [tag 4.7.1-stable do Godot](https://github.com/godotengine/godot/releases/tag/4.7.1-stable). A camada de plataforma deriva do [fork de SeleDreams](https://github.com/SeleDreams/godot-4-3ds). O repositório inclui a licença MIT do motor, seu arquivo de créditos e os avisos preservados no código.
