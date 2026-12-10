# ScriptPIE

**Linguagem de programação estilo BASIC com tipagem estática e motor cíclico de automação, integração de dispositivos, desktop e comunicação.**

[English](README.md) · [Documentação](docs/README.md) · [Exemplos](examples/) · [Distribuições](https://github.com/marcosbom/ScriptPIE/releases)

![IDE ScriptPIE](docs/layout-reference.png)

Inspirado na filosofia de GlovePIE, FreePIE e AutoIt, o ScriptPIE reúne uma linguagem estruturada, IDE gráfica, depurador e extensões nativas.

## Principais recursos

- Variáveis tipadas, arrays, classes, módulos, funções e procedimentos.
- Inicialização, Loop Principal automático, temporizadores, workers e funções temporais.
- Teclado, mouse, joysticks, controles, Wiimote e Force Feedback, conforme os dispositivos e drivers.
- Serial, HID, UDP, Bluetooth, automação de desktop, áudio e voz offline opcional.
- Extensões SPX e bibliotecas SPI.
- IDE com breakpoints, Watch, ajuda contextual e monitor de dispositivos.
- Runtime Windows independente do Qt e exportação de executáveis.

## Primeiros passos

Consulte as [distribuições](https://github.com/marcosbom/ScriptPIE/releases), abra um [exemplo básico](examples/Basico/) e explore o [guia completo](docs/USER_GUIDE.md).

No Loop Principal:

```vb
Static ciclos As Long
ciclos = ciclos + 1
```

Adicione `ciclos` ao Watch para acompanhar o contador.

## Plataformas

Windows x64 é o alvo atual da IDE e do runtime. O Core C++17 é portátil; Linux, Raspberry Pi e Android são alvos de evolução, não distribuições completas já disponíveis.

A versão do fonte está em [VERSION](VERSION). Veja o [roadmap](docs/ROADMAP.md) e a [evolução dos objetos internos](docs/BUILTIN_OBJECTS_ROADMAP.md).

## Código e desenvolvimento

- [Código-fonte](src/), [testes](tests/) e [scripts de compilação](scripts/).
- [Documentação técnica](docs/README.md) e [guia de referência](docs/USER_GUIDE.md).
- [Licença MIT](LICENSE) e [licenças de terceiros](THIRD_PARTY.md).
