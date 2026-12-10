# ScriptPIE

**Linguagem de programação estilo BASIC e motor cíclico de automação de dispositivos, integração de hardware, desktop e comunicação.**

[English](README.md) · [Exemplos](examples/Basico/) · [Licença](LICENSE) · [Histórico](CHANGELOG.md) · [Distribuições](https://github.com/marcosbom/ScriptPIE/releases)

O ScriptPIE reúne uma linguagem tipada, execução cíclica automática, IDE gráfica com depurador e extensões nativas SPX. É inspirado na filosofia de ferramentas como GlovePIE, FreePIE e AutoIt.

## Recursos

- Variáveis tipadas, arrays, classes, módulos, funções e procedimentos.
- Inicialização, Loop Principal, timers, workers e funções temporais de entrada.
- Teclado, mouse, joystick, XInput, DualShock, Wiimote, joystick virtual e Force Feedback, conforme dispositivos e drivers disponíveis.
- Serial, HID, UDP, Bluetooth, automação de desktop, áudio e voz offline opcional.
- Extensões SPX e bibliotecas de código SPI.
- IDE Qt com breakpoints, Watch, ajuda contextual e monitor de dispositivos.
- Runtime Windows independente de Qt e exportação de executáveis.

## Primeiro exemplo

No Loop Principal:

```vb
Static ciclos As Long
ciclos = ciclos + 1
```

Adicione `ciclos` ao Watch para acompanhar seu valor. Variáveis Static preservam o estado entre ciclos.

## Plataformas

Windows x64 é o alvo atual do runtime e da IDE. O núcleo C++17 é portátil; Linux, Raspberry Pi e Android são alvos de evolução, não distribuições completas já disponíveis.

A versão do código-fonte fornecido é 2.0.3. O pacote binário Windows fornecido separadamente é 1.3.4.

## Arquitetura

O Core vem sendo desacoplado das implementações de hardware. A versão 2.0.3 introduz provedores de ciclo SPX e a integração temporal de botões externos; XInput, DualShock e Registry passam a ser extensões.

## Estado do repositório

A publicação está sendo inicializada. O código completo, a documentação de referência e os arquivos ZIP ainda não estão todos disponíveis neste repositório.

## Licença

O ScriptPIE é distribuído sob a licença MIT. Componentes de terceiros conservam suas próprias licenças.
