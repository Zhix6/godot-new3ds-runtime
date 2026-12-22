# Estado do runtime para New Nintendo 3DS XL

## Propósito

Desenvolver e validar um runtime nativo do Godot 4.7.1 para projetos offline no New Nintendo 3DS XL. O caso de uso que motivou o trabalho é o PUE. A prioridade para avaliar a viabilidade do projeto é conseguir carregar cenas 3D com texturas, manter interação estável e oferecer suporte de interface suficiente para as duas telas.

## Trabalho realizado

| Entrega | Resultado |
| --- | --- |
| Executável homebrew ARM | Carrega o pacote de diagnóstico `Game.pck` de formato 4 no cartão e inicia a cena Godot. Confirmado no New 3DS XL. |
| Malhas 3D sólidas | O PICA200 desenhou o cubo e o prisma. A cena testa posições comuns e comprimidas. O log registrou 60 vértices. Confirmado no console. |
| Decodificação PNG e WebP | Imagens CTEX sintéticas de 64 × 64 e 8 × 8 passaram pela conferência de tamanho e pixels. Confirmado no console. |
| Canvas 2D r2 | Citro2D desenhou os dois painéis na tela superior após o botão A. A revisão r2 corrigiu o registro duplicado do renderizador Canvas e o log limpo foi confirmado no aparelho. |
| Texturas em malhas 3D | As revisões anteriores produziram tela preta e travamento em testes no aparelho. O diagnóstico UV 3D compilou e o pacote foi verificado. O quadriculado nos dois modelos e a alternância dos modos foram confirmados no New 3DS XL. |

O diagnóstico UV 3D usa as malhas e o PNG sintético da cena já validada. O primeiro X usa um buffer de vértices com o shader que expõe UV, ainda com cores sólidas. O segundo X reutiliza o caminho de upload de imagem do Canvas e passa a amostrar a textura. A r2 ajusta o encerramento após o relato de travamento em Fechando software. A correção ainda precisa ser confirmada no hardware.

## Como compilar

Use Linux ou WSL com Python 3, SCons e devkitPro. O SDK precisa ter devkitARM, libctru, Citro2D, Citro3D, FreeType, bzip2, libpng e zlib para 3DS, além das ferramentas `picasso`, `smdhtool` e `3dsxtool`. A compilação de referência usou `/opt/devkitpro`.

Na raiz deste repositório, obtenha uma árvore dedicada com a versão exata do Godot e aplique a camada de plataforma incluída.

```sh
git clone --depth 1 --branch 4.7.1-stable https://github.com/godotengine/godot.git ../godot-4.7.1-3ds
bash tools/build-uv.sh ../godot-4.7.1-3ds
```

O script aplica `overlay/` à árvore informada, gera o PCK de teste, compila `platform=3ds target=template_release` e monta `dist/3ds/GodotUV47r4/`, pronta para copiar para o SD. Defina `DEVKITPRO` se o SDK estiver em outro local e `JOBS` para ajustar o paralelismo. Edite as fontes em `overlay/` antes de repetir o build.

### Arquivos para manutenção

- `overlay/platform/3ds/godot_3ds.cpp` escolhe o PCK do cartão e inicia o motor.
- `overlay/platform/3ds/os_3ds.cpp` lê os controles e executa o ciclo principal.
- `overlay/platform/3ds/servers/pica_renderer.cpp` contém os caminhos 3D, o diagnóstico UV e o Canvas 2D.
- `overlay/platform/3ds/servers/pica_scene.pica` e `pica_uv_probe.pica` são os shaders montados pelo Picasso.
- `overlay/platform/3ds/smoke/` gera a cena original e os recursos de teste.
- `overlay/servers/rendering/dummy/` contém as mudanças no Godot necessárias para o backend.

## Sequência automática

Na r4, pressione **Y** na abertura para executar os seis casos registrados e sair. Cada caso grava START e PASS ou FAIL no SD em 3ds/GodotUV47r4/test-results.log. O relatório é acumulado e cada linha é gravada ao ocorrer, para preservar o último ponto mesmo se o teste travar. A suíte verifica decodificação, pixels de referência e submissão ao renderizador. A imagem final é conferida no console. O menu HOME usa um caminho separado do modo automático.

Registre cada novo diagnóstico em probe_cases no arquivo pica_renderer.cpp, com preparação, duração e verificação. O botão Y executa a lista inteira da versão compilada.

O manifesto local do PUE indica versão 1.0.12. O cabeçalho do pacote ao lado do manifesto indica PCK formato 4 e Godot 4.7.1. O arquivo ocupa 1,36 GB. O teste no console deve registrar montagem do pacote, cena inicial, primeiro quadro e memória em uma build separada da suíte. O pacote do jogo permanece local.

## O que falta

O relatório da r4 no New 3DS XL registrou **6 de 6** casos aprovados. Na saída automática, o log confirmou a liberação da GPU e a finalização do motor antes da liberação dos serviços da plataforma. O retorno ao Homebrew Launcher e a saída pelo menu HOME não foram observados pelo relatório.

1. **Validar o encerramento da revisão r4 no console.** Rodar a sequência com Y e testar HOME > Fechar em uma segunda sessão. Registrar o último estágio de saída se houver travamento.
2. **Ampliar a cobertura gráfica depois que o quadriculado funcionar.** Usar cenas próprias para validar materiais, transparência, sprite 2D sobre o mundo 3D, interface, entrada por toque, segunda tela e mudanças de cena. O Canvas validado hoje desenha retângulos e imagens na tela superior.
3. **Medir memória, tempo de quadro e estabilidade.** Exercitar trocas de cena, reutilização de texturas, carregamentos repetidos e gravação local. Implementar e validar áudio nativo. O teste atual usa o driver de áudio Dummy.
4. **Avaliar a compatibilidade de ponta a ponta.** Medir quais recursos o projeto-alvo precisa para mapa, interiores, diálogos, eventos, salvamento e batalhas. Priorizar uma sequência offline que percorra carregamento, interação e combate. A campanha e as missões secundárias completas continuam pendentes.

Ao reportar uma revisão, distinga o que apenas compilou do que foi observado no console. Inclua versão do pacote, tela exibida e última linha do log.
