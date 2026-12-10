# ScriptPIE — Guia de referência
IDE portátil e motor cíclico de automação por scripts para Windows x64, sob **Licença MIT** ([`LICENSE`](../LICENSE)).

- **Áudio e Voz offline:** controle WASAPI e reprodução polifônica ([`Audio` / `Sound`](AUDIO_API.md), `examples/Audio_Voz/Audio_Controle.spie`) e extensão opcional [`#Library "Speech.spx"`](SPEECH_API.md) com síntese neural Piper (sherpa-onnx) e reconhecimento offline Vosk em **PT-BR** e **EN-US** (`examples/Audio_Voz/Speech_Voz.spie`).
- **Navegador de Objetos (`F2`) e Documentação Interativa (`F1`):** janela flutuante com 2 abas (objetos integrados, bibliotecas `.spx`, símbolos do projeto atual e árvore pesquisável de todos os guias de `docs/`).
- **Runtime Standalone sem Qt e Executável Único (`.exe`):** via **`Arquivo → Exportar Executável (.exe)…`**, empacota seu `.spie` + `Library/` + `Include/` em um único `.exe` compacto (MSZIP nativo) que extrai para a subpasta `.\<Nome>\` preservando edições locais, grava `<Nome>.log`, roda na bandeja do sistema (*Pausar/Continuar*, *Ver Log*, *Depurar no ScriptPIE…*, *Fechar*) e mantém `Ctrl+Alt+F12`.
- **Menus completos na IDE:** barra de menus integrada (**Arquivo**, **Editar**, **Projeto**, **Executar**, **Ajuda**), **Recentes** (10 últimos `.spie`), **Exemplos** recursivos por pasta, **Gerenciador de Bibliotecas `.spx` / `.spi`**, **Atalhos** e **Sobre** ([`IDE_LAYOUT.md`](IDE_LAYOUT.md)).

## Referência rápida

Estado consolidado, pendências e ordem recomendada: [Roadmap do projeto](ROADMAP.md).

Regra oficial de versionamento (`MAJOR.MINOR.PATCH`), arquivo `VERSION` e `System.Version`: [Versionamento](VERSIONING.md).

Funções globais BASIC escolhidas para String: [API String](STRING_API.md). Casts numéricos de String e Val para extrair números em texto/moeda: [Conversão numérica](NUMERIC_TEXT.md).

[Atribuições compostas](COMPOUND_ASSIGNMENT.md): operadores como `+=` e `And=`, com avaliação única do destino.

Constantes, funções matemáticas e transformações sem histórico: [API matemática](MATH_API.md).

Suavização por ciclo, filtros, FPS no script e intervalo em ms: [API de filtros](FILTERS_API.md).

Relógio, FPS, limites de execução e afinidade de CPU: [objeto `System`](SYSTEM_API.md).

Fusão de orientação por quaternion em 6 ou 9 eixos: [Mahony e Madgwick](ORIENTATION_FUSION.md). Exemplo: `examples/Matematica_DSP/Fusao_Orientacao.spie`.

Larguras fixas, arrays contíguos e Type packed para DLLs/protocolos: [Layout binário](BINARY_LAYOUT.md).

Declare Function/Sub e buffers ANSI/Unicode: [API de DLLs](DECLARE_API.md).

Atalhos, indentação, navegação e depuração por linha/ciclo: [IDE e depuração](IDE_DEBUG.md).

Sugestões após ponto/As/=, tooltip de assinatura em 1 s, ajuda por clique e controles de execução: [Produtividade da IDE](IDE_PRODUCTIVITY.md).

Posição/tamanho/estado da janela e snippets com campos ligados e Tab/Shift+Tab: [Janela e snippets](WINDOW_AND_SNIPPETS.md).

Formato `.spie` v3 e **Projeto → Propriedades…** (`Alt+Enter`): [Projetos e configurações](PROJECT_FORMAT.md). Colunas Unicode, tabela de erros e aba Desempenho: [Diagnósticos e medições](DIAGNOSTICS_PERFORMANCE.md).
[Inicialização e escopos](INITIALIZATION.md): preparação antes do primeiro ciclo, `Public`/`Public Const` e seleção de porta serial. Exemplo: `examples/Basico/Inicializacao.spie`.

Passo por cima em Shift+F8 e saída da rotina em Ctrl+F8: [Avanço por chamadas](DEBUG_DEPTH_STEPS.md).

HeapSort/ShellSort C++ tipados, com início/final opcionais: [Ordenação numérica](SORTING_API.md). Exemplo: `examples/Tipos/Ordenacao.spie`.

Portas COM genéricas, RS232/USB-serial e filas binárias: [objeto Serial](SERIAL_API.md). Exemplos: `Serial_Portas.spie` e `Serial_Terminal.spie`.

Validacao fisica de serial binaria, Raw HID e controles; slots preservados na reconexao: [Testes de hardware](HARDWARE_TESTS.md).

[Funções e Procedimentos](PROJECT_CODE.md): exportação `.spi`, módulos e classes com `#Include`, e extensões nativas `.spx` com `#Library`.
[Enum](ENUM.md): constantes inteiras nomeadas para modos, estados e máscaras.
Operações de arquivo, pastas e unidades em caminhos absolutos: [Classe `Files`](FILES_API.md).
[Objeto `Profile`](PROFILE_API.md): leitura e escrita de INI em CP1252, criação de padrões e migração das antigas funções globais.
[Objeto `Timer`](TIMER_DESIGN.md): cronômetro, contagem de disparos e `AddressOf` ao fim do Loop Principal. Exemplo: `examples/Tempo_Concorrencia/Timer.spie`.
[Objeto `Thread` e contexto `Worker`](THREADS_DESIGN.md): processamento concorrente isolado, filas e cancelamento. Exemplo: `examples/Tempo_Concorrencia/Thread.spie`.
[Objeto `Filter`](FILTERS_API.md#objeto-filter): filtros com histórico por instância. Exemplo: `examples/Matematica_DSP/Filter.spie`.
[Objeto `UDP`](UDP_DESIGN.md): envio binário/texto, broadcast e listener com fila independente por instância. Exemplo: `examples/Hardware/UDP.spie`.
[Objeto `Json`](JSON_API.md): leitura, navegação e edição de objetos aninhados e arrays. Exemplo: `examples/Texto/Json_Navegacao.spie`.
[Serviço `Clipboard`](CLIPBOARD_API.md): formatos VB6, texto Unicode e exportação BMP/PNG. Exemplo: `examples/Windows_Sistema/Clipboard.spie`.
[Serviço `Windows`](DESKTOP_AUTOMATION_DESIGN.md#2-windows): busca por título/PID, janela ativa, foco e geometria. Exemplo: `examples/Windows_Sistema/Windows.spie`.
[Serviço `Controls`](CONTROLS_API.md): localizar controles Win32, ler e escrever texto e acionar botões. Exemplo: `examples/Windows_Sistema/Controls.spie`.
[`Processes` e `Process`](PROCESSES_API.md): descobrir PIDs no sistema e lançar ou acompanhar um processo por instância. Exemplo: `examples/Windows_Sistema/Processes.spie`.
[Registro do Windows](REGISTRY_API.md): `Registry` consulta e grava `REG_SZ` e `REG_DWORD` e pode criar valores padrão explicitamente.

Objeto `Joystick` padrão (auto-attached no 1º controle) e `As New Joystick` (`Attach`/`AttachById`/`AttachByPath`/`Detach`, `Name`, `VID`, `PID`, `Path`, `SerialNumber` e inventário): [Controle físico e identidade](JOYSTICK_IDENTITY.md).

Objeto [`XInput`](XINPUT_API.md): controles XInput físicos nativos do Windows (slots `1..4`), instância padrão em `Attach(1)` e `As New XInput`, gatilhos independentes, Y padronizado, 15 botões temporais, vibração persistente (`LeftMotor`/`RightMotor`) e bateria. Exemplo: `examples/Controles/XInput.spie`.

[`VirtualJoy`](JOYSTICK_OUTPUT_DESIGN.md): joystick virtual vJoy, descoberta de capacidades, saídas de eixos/botões/POV e leitura de force feedback do jogo. Exemplo: `examples/Controles/VirtualJoy.spie`.

[`Joystick.FFB` e `HasFFB`](FFB_DESIGN.md): saída de Force Feedback físico via DirectInput (força direta persistente e controle manual por `Effect(Id)`), compartilhando o modelo de `VirtualJoy.FFB`. Exemplo: `examples/Controles/Joystick_FFB.spie`.

[Supressão de teclado físico (`Keyboard.Block`)](KEYBOARD_BLOCK_API.md): bloqueio seletivo ou total de teclas físicas (`Block`, `Unblock`, `BlockAll`, `UnblockAll`, `IsBlocked`, `BlockedKeys`) sem driver e sem autobloqueio das saídas virtuais do próprio ScriptPIE, preservando `F12` e `Ctrl+Alt+F12`. Exemplo: `examples/Controles/Keyboard_Block.spie`.

[Objeto `Bluetooth`](BLUETOOTH_API.md): descoberta, inventário e pareamento nativo via `bthprops.cpl` sem travar o Loop, incluindo `Bluetooth.PairWiimote("Auto")` com PIN binário automático para **SYNC** (permanente) e **1+2** (temporário) + ativação do driver HID. Exemplo com assistente Gui e volante vJoy: `examples/Controles/Wiimote/Wiimote_Bluetooth_Volante.spie`.

[Conexões de dispositivos](DEVICE_CONNECTIONS.md): `Connected`, comportamento ao desconectar e como retomar sessões Serial e HID.

Enumeracao HID com filtros opcionais VID/PID e caminhos por colecao: [API HID](HID_API.md). Exemplo: `examples/Hardware/HID_Enumeracao.spie`.

Literais `0x`/`0b`, grupos visuais de 2/4/8/16 e 8/16/32/64 digitos, sem remover zeros: [Bases numericas](INTEGER_LITERALS.md). Exemplo: `examples/Tipos/BasesNumericas.spie`.

Abertura HID por caminho, tamanhos automaticos, filas de relatorios e ReadHID/WriteHID: [Sessoes HID](HID_IO_API.md). Exemplos: `examples/Hardware/HID_Eco.spie` e `examples/Hardware/HID_Feature.spie`; GetHIDFeature/SetHIDFeature usam o canal de controle sincrono, com Report ID e buffers Byte.

Motor completo Voodoo por objeto padrão Regex e instâncias `As New Regex`, com cursor e resultados: [Regex](REGEX_API.md). Exemplos: `examples/Texto/Regex_Busca.spie` e `examples/Texto/Regex_Instancias.spie`.

Split com separador completo, Token(N) independente e instâncias `As New Split`: [Split](SPLIT_API.md). Exemplo: `examples/Texto/Split_Fontes.spie`.

Date especial de Double/OLE, calendário estrito e DateTime com ordem explícita: [Datas](DATE_API.md). Exemplo: `examples/Tipos/Datas.spie`.

Format para números/datas e parâmetros BASIC Any com VarType/TypeName: [Format e polimorfismo](FORMAT_ANY.md). Exemplo: `examples/Tipos/Format_Any.spie`.

Currency de ponto fixo decimal, quatro casas e contas de centavos exatas: [Currency](CURRENCY_API.md). Exemplo: `examples/Tipos/Currency_Centavos.spie`.

Arrays dinâmicos, ReDim/Preserve, For Each tipado e retorno de arrays com limites dinâmicos ou fixos: [Arrays dinâmicos](DYNAMIC_ARRAYS.md). Exemplos: `examples/Tipos/Arrays_Dinamicos.spie` e `examples/Tipos/Retorno_Arrays.spie`.

## Executar

Contrato dos controles e proteção contra tecla mantida: [EXECUTION_KEYS.md](EXECUTION_KEYS.md).

Extraia o ZIP completo e abra `ScriptPIE.exe`. As bibliotecas acompanham o programa. A aplicação não precisa de .NET instalado. As configurações e a sessão ficam em `data/session.spie`, junto ao executável, em uma pasta gravável.

- **F5 ao soltar:** Executar quando parado, Pausar durante execução e Continuar quando pausado; o botão muda de nome/ícone/função.
- **F12 ao soltar:** Stop e liberação das saídas. F6 deixou de parar.
- **F8 ao soltar:** parado, pausa antes da primeira instrução da Inicialização ou do ciclo 0; pausado, avança uma instrução. Não solicita pausa durante execução.
- **Shift+F8 ao soltar:** passa por cima da chamada, executando-a sem parar em seu interior, salvo breakpoint.
- **Ctrl+F8 ao soltar:** termina a rotina atual e para na próxima instrução executável de um chamador.
- **F9:** alternar breakpoint; clique na margem faz o mesmo.
- **Shift+F2:** ir à declaração entre as abas e arquivos `.spi` incluídos, respeitando escopos e campos de Type.
- **Ctrl+T:** formatar e indentar estruturalmente a aba.
- **Ctrl+F / F3 / Shift+F3:** busca, próxima e anterior na aba atual.
- **Ctrl+Alt+F12:** parada global, quando o atalho está disponível no Windows.
- **Ctrl+N / Ctrl+O / Ctrl+S:** novo / abrir / salvar projeto. Exporte a aba **Funções e Procedimentos** pelo botão **Salvar como .spi…**.
- **Ctrl+/:** comentar/descomentar linhas.
- **Ctrl+Shift+F no editor:** formatar a aba inteira.
- A linha é formatada automaticamente ao sair dela por Enter, setas, clique ou mudança de foco/aba.
- Duplo clique em uma propriedade de dispositivo: adicionar ao Watch.
- `Output.Keyboard.B` no Watch mostra a saída; `Keyboard.B` mostra a entrada física.

## Exemplo mínimo

```vb
Keyboard.B = Keyboard.A
```

Abra um editor de texto para observar a saída. Inicie o script no ScriptPIE, volte ao editor e segure A: o ScriptPIE acrescentará B enquanto A estiver fisicamente pressionado. A entrada original não é bloqueada nem substituída.

```vb
if Joystick.Connected then
    Keyboard.Space = Joystick.Button1
    Mouse.DeltaX = DeadZone(Joystick.X, 0.15) * 5
    Mouse.DeltaY = DeadZone(Joystick.Y, 0.15) * 5
endif
```

## Escopo desta entrega

- Sessoes HID: abertura por caminho, tamanhos automaticos, ReadHID/WriteHID e GetHIDFeature/SetHIDFeature binarios, estado e fechamento.

- Enumeracao HID: ListHID com filtros VID/PID independentes e caminhos, nomes, fabricante, serie e Usage Page/Usage.
- Objeto `Serial`: enumeração e metadados, abertura e fechamento, leitura e escrita, filas e DTR/RTS.
- Windows x64: teclado e mouse físicos por Raw Input, inclusive em segundo plano.
- Joysticks/gamepads por SDL3, com monitor e detecção de conexão/desconexão; o mesmo caminho de dispositivo retoma seu slot durante a sessão.
- Saídas de teclado, botões, movimento relativo e roda do mouse por SendInput.
- Editor com as abas Inicialização, Loop Principal e Funções e Procedimentos, números de linha, realce, snippets, log, erros e Watch.
- `Dim`, atribuições, expressões, `X++` / `X--`, `Inc X` / `Dec X`, `For`/`Next` com `Step` e `While`/`Wend`.
- `If` curto ou em bloco. No bloco, `ElseIf` testa condições Boolean em ordem até a primeira verdadeira; `Else` é opcional. `End If` e `EndIf` são equivalentes. Exemplo: `examples/Basico/If_ElseIf.spie`.
- `Select Case`, família `Do/Loop`, `Exit Do`, `Exit For` e separador de instruções `:`.
- `Const` tipado/inferido e arrays unidimensionais tipados, com limites constantes inclusivos, parâmetros ByRef/ByVal e inspeção no Watch.
- Rótulos, GoTo, On Error GoTo/Resume Next/GoTo 0, Resume e objeto Err com catálogo de erros.
- `Option String Code ANSI` ou `Unicode` (padrão), com cabeçalho DWORD de bytes, terminador e consultas Len/LenB.
- Deslocamento inteiro `<<` / `>>`, respeitando a largura de Byte/Integer/Long e o sinal.
- `Sub` e `Function`, parâmetros `ByVal`/`ByRef`, `Optional`, variáveis locais e `Static`, `Return`, atribuição ao nome da função e `Exit Sub`/`Exit Function`.
- Tipos Byte (8 bits sem sinal), Short (16), Integer (32) e Long (64) com sinal; Float, Double, Boolean e String.
- And/Or/Xor/Not tipados, concatenação String & String, divisão inteira/Mod e casts explícitos como (Double)valor.
- Funções globais: Abs, Min, Max, Clamp, DeadZone, LBound e UBound.
- PI/HALF_PI/TWO_PI/DEG_TO_RAD/RAD_TO_DEG/EULER; trigonometria, potências, logaritmos, arredondamento e Map/Lerp/Wrap/WrapAngle/AngleDelta.
- Funções globais de String no estilo BASIC/VB6: Left/Right/Mid, Chr/Asc, Trim, Len/LenB, caixa, buscas, comparação, Replace e repetição.
- AST criada ao iniciar. No Loop v2, `Dim` reinicializa a cada ciclo; `Static` mantém o valor.
- Frequências 30, 60, 90, 120 FPS e modo Máximo; todos respeitam pausa mínima real de 1 ms após o trabalho do ciclo.
- Pressed/Released, PressCount/ReleaseCount, HeldTime/HeldDown, Every e relógio monotônico congelado por ciclo.
- `Filter` com nove modos e histórico por instância; `System.FPS` gravável e `System.DeltaTimer` em ms.
- Projeto estável `.spie` versão 1: JSON UTF-8 com textos, Watch, FPS, divisórias e breakpoints; validação antes de aplicar, metadados adicionais preservados e salvamento atômico.

A aba Funções e Procedimentos aceita Declare Function/Sub, Sub/Function, Type, Const de módulo e comentários. Instruções soltas nessa aba e declarações de rotinas no Loop Principal são rejeitadas com diagnóstico. Date está entregue com DateTime, ordem explícita, calendário estrito e armazenamento OLE de oito bytes; veja docs/DATE_API.md.

## IDE e depuração — entrega 7A

Refinamento 7B: painel inferior compacto alinhado somente ao código, com abas independentes de Log, Erros e Debug; Ajuda Contextual ocupa a altura lateral completa. FPS e Rotinas abrem listas escuras imediatamente abaixo do campo, sem faixas vazias. A busca possui botão X legível. O combo oferece 30/60/90/120 FPS e Máximo.

A seleção de FPS é salva pelo valor, com leitura compatível dos índices antigos (30/60/120/Máximo). Projetos antigos recebem as novas proporções verticais ao abrir, sem alterar código ou Watch. Detalhes: [layout 7B](IDE_LAYOUT.md).

F5 executa/continua, F12 para, F9 alterna breakpoints e F8 avança por instrução. Iniciar com F8 executa o primeiro ciclo e para antes da primeira instrução executável do segundo; breakpoints podem interromper antes. Declarações e seus inicializadores são executados sem paradas de passo. Rotinas BASIC são percorridas por dentro, com locais/parâmetros no Watch; DLLs são uma única chamada externa.

O botão **1 ciclo** termina o ciclo atual e para no início do próximo, respeitando breakpoints. Durante a pausa, as saídas do último ciclo publicado permanecem mantidas; o ciclo em depuração só publica quando termina. F12 libera tudo. Entradas/relógios ficam congelados no snapshot; o próximo intervalo real inclui a pausa. Espera/inspeção do depurador ficam fora do orçamento temporal, e o piso de descanso de 1 ms permanece após todo o trabalho de cada ciclo concluído.

Linha amarela/seta indicam a próxima instrução; círculos vermelhos indicam breakpoints, persistidos opcionalmente no projeto. Shift+F2 navega para declarações, e a lista Rotinas… permite acessar Sub/Function/Declare. Ctrl+F abre busca, F3 avança com retorno ao início e Shift+F3 busca anterior. Ctrl+T aplica grafia/espaçamento e quatro espaços por nível, em um único Undo; Ctrl+Shift+F conserva a indentação manual.

Contrato completo: [IDE_DEBUG.md](IDE_DEBUG.md). Exemplo sem saídas: examples/Depuracao.spie.

## Declare e DLLs — armazenamento direto ANSI/Unicode

Declare Ansi usa char* e exige Option String Code ANSI; Declare Unicode usa wchar_t* UTF-16 e exige Option String Code Unicode (padrão do script). Uma assinatura com String incompatível gera erro 1005 em compilação. Assinaturas somente numéricas não dependem da opção.

ByRef variável String fornece seu armazenamento original, com um DWORD de tamanho em bytes imediatamente antes dos dados. Referências repetidas compartilham o endereço; ByVal/literais/expressões usam cópia independente. Uma DLL que escreve NUL não encurta a String: o script usa o comprimento retornado e Left/Mid/InStr quando quiser ajustar o valor.

```vb
Nome = Space(63)
Capacidade = 64
Sucesso = NomeComputador(Nome, Capacidade)
// Len(Nome) continua 63 após a DLL.
If Sucesso <> 0 Then Nome = Left(Nome, Capacidade)
```

Any permanece ByRef para armazenamento fixo. DWORD usa Integer e ponteiros usam Long. Retorno As String copia imediatamente um ponteiro C externo no padrão correspondente, sem assumir sua liberação. Err.LastDllError é capturado antes do tratamento do retorno. Chamada síncrona fora do prazo BASIC; Stop aguarda e o descanso mínimo real de 1 ms permanece.

Contratos: [DECLARE_API.md](DECLARE_API.md) e [STRING_STORAGE.md](STRING_STORAGE.md). Exemplos separados: `Declare_DLL.spie` (Unicode) e `Declare_DLL_ANSI.spie`.

## Base binária e Type packed — entrega 6D

Integer agora tem 32 bits, Short tem 16 e Long mantém 64; Byte continua sem sinal de 8 bits. Arrays numéricos usam armazenamento contíguo do tipo físico, sem Value por elemento. ByRef exige o mesmo tipo e não faz cópia de ida/volta; ByVal mantém sua cópia independente.

```vb
Type Pacote
    Tag As Byte
    Valor As Integer
End Type

Dim p As Pacote
Dim wire(4) As Byte
p.Tag = 170
p.Valor = 305419896
WriteBytes(p, wire)
Dim tamanho As Long = SizeOf(Pacote)            // 5
Dim posicao As Long = OffsetOf(Pacote, "Valor") // 1
```

Type usa Pack 1 por padrão, sem padding interno/final; tipos aninhados e arrays fixos são aceitos. Pack 2/4/8 pode ser explícito para acompanhar uma ABI. String dinâmica não é campo fixo: use Byte(). SizeOf/OffsetOf consultam posições/tamanhos; WriteBytes/ReadBytes recebem Optional BigEndian=False e convertem por campo/elemento. O armazenamento nativo Windows é little-endian, enquanto o protocolo pode ser little ou big-endian explicitamente.

A ponte C++ Runtime::withNativeBuffer fornece o endereço original e stride de arrays/Type para uma chamada nativa síncrona; uma DLL de teste verifica o layout e altera os dados sem copiar de volta. O Declare sobre essa base está disponível na entrega 6E. Contrato: [BINARY_LAYOUT.md](BINARY_LAYOUT.md); exemplo sem saídas: examples/TiposBinarios.spie.

**Migração:** a antiga regra Integer=Long de 64 bits foi substituída. Use Long quando precisar da antiga faixa e ajuste parâmetros ByRef para o tipo exato. Os arquivos/sessão do usuário não são reescritos automaticamente.

## Filtros com histórico, FPS no script e DeltaTimer

```vb
// Inicialização
Public Eixo As New Filter
Eixo.Mode = FilterMode.Smooth
Eixo.Factor = 0.20
System.FPS = 100

// Loop Principal
Eixo.Update(Joystick.X)
```

System.FPS aceita inteiro de 0 a 1000 (zero = máximo) e configura a próxima espera após um ciclo válido. Ler após atribuir retorna a configuração pendente. A última atribuição vence, a taxa persiste quando não atribuída e falhas revertem a configuração da instrução/chamada. O combo define a taxa inicial de cada Run; o script prevalece quando atribui. A pausa real de 1 ms após todo o trabalho permanece em todos os modos.

`System.DeltaTimer` é `Double` somente leitura, em **milissegundos reais entre inícios de ciclos**. Os modos `FilterMode.Derivative` e `FilterMode.Integrate` recebem o intervalo explicitamente em `Update`.

Cada instância mantém seu próprio histórico. `Update` insere uma amostra, `Value` consulta a saída e `Reset()` limpa o histórico preservando a configuração. Veja o [contrato de Filter](FILTERS_API.md) e o [exemplo dos nove modos](../examples/Matematica_DSP/Filtros.spie).

## Matemática e transformações sem histórico — entrega 6B

As constantes `PI`, `HALF_PI`, `TWO_PI`, `DEG_TO_RAD`, `RAD_TO_DEG` e `EULER` são Double e somente leitura; podem compor Const e padrões de Optional. Funções novas: Sin/Cos/Tan, Asin/Acos/Atan/Atan2, Sqrt/Pow/Sq, Exp/Log/Log10, Radians/Degrees, Floor/Ceil/Round/Trunc e Hypot. Todas retornam Double; trigonometria usa radianos e Atan2 recebe **(y, x)**.

**Round arredonda metades para longe de zero:** Round(2.5)=3 e Round(-2.5)=-3. Não é arredondamento bancário. Floor vai para -infinito, Ceil para +infinito e Trunc para zero.

```vb
Const Angulo As Double = PI / 6
Dim seno As Double = Sin(Angulo)
Dim direcao As Double = Degrees(Atan2(1, -1))
Dim centro As Double = Map(512, 0, 1024, -1, 1)
Dim limitado As Double = Map(150, 0, 100, -1, 1)
Dim livre As Double = Map(150, 0, 100, -1, 1, False)
Dim diferenca As Double = Degrees(AngleDelta(Radians(179), Radians(-179)))
```

Map recebe cinco números e um Optional Boolean `limitar=True`; posição vazia usa o padrão. Calcula em reais, admite faixas invertidas, limita por padrão e extrapola com False. Limites de entrada iguais são erro 5. Lerp(a,b,t) interpola sem limitar t. Wrap(x,min,max) usa [min,max), com min < max. WrapAngle usa [-PI,PI); AngleDelta(origem,destino) retorna a menor diferença angular com sinal, em radianos; empate de meia volta retorna -PI.

Não há histórico nem dependência de FPS nessas transformações. String/Boolean não são números; `limitar` requer Boolean. Domínio inválido gera erro 5; overflow, 6; tipo incompatível, 13. Atan2(0,0) é inválido; Log é natural e exige argumento positivo; Sqrt exige não negativo; Asin/Acos exigem -1..1. Pow(0,0)=1. Underflow finito pode retornar zero.

Inteiros são promovidos a Double nessas funções e podem perder precisão acima de 2^53. As chamadas seguem a regra atual de expressões de execução, sem chamadas em Const/Optional; as constantes matemáticas podem ser usadas nessas expressões constantes. Veja o contrato completo em [MATH_API.md](MATH_API.md) e o exemplo sem saídas `examples/Matematica_DSP/Matematica.spie`.

## Tempo, bordas e agendador — entrega 6

### Captura e duplo buffer

No início de cada ciclo, o backend captura atomicamente os estados atuais, contadores de transição e timestamps de pressão. O primário fica congelado durante o script. Ao concluir a execução do ciclo, seus estados são copiados ao secundário. Raw Input/SDL continuam coletando em um estado vivo separado; eventos recebidos durante a execução/espera ficam para a próxima captura.

Só a captura de execução drena as transições. Leituras do monitor não as consomem. O primeiro snapshot sincroniza os dois buffers, descarta bordas anteriores ao Run e começa a duração das entradas já pressionadas a partir dessa captura.

Raw Input filtra os eventos sintéticos e repetições de make de uma tecla já mantida não geram novas subidas. Teclas e botões de vários dispositivos físicos são agregados pelo estado lógico: uma segunda tecla A pressionada enquanto outra A está mantida não cria uma nova borda de Keyboard.A. O SDL conserva eventos de botões na fila e usa consulta de estado como complemento; novos controles são sincronizados sem pressionamento artificial. Remoção ressincroniza e mantém a parada/liberação de saídas já existente.

### Consultas de entrada

| Função | Resultado do snapshot atual |
| --- | --- |
| `Pressed(Keyboard.A)` | Ocorreu pelo menos uma subida no intervalo |
| `Released(Joystick.Button1)` | Ocorreu pelo menos uma descida |
| `PressCount(Keyboard.A)` | Quantidade de subidas |
| `ReleaseCount(Mouse.LeftButton)` | Quantidade de descidas |
| `HeldTime(Keyboard.A)` | Segundos da pressão atual; zero quando solta |
| `HeldDown(Keyboard.A, 0.5)` | Está pressionada há pelo menos 0,5 segundo |

O argumento de entrada é uma **referência a propriedade**, vinculada pelo compilador; a linguagem não converte Boolean em enum. São aceitas teclas, modificadores agregados, botões do mouse e botões de `Joystick` (padrão ou `As New Joystick`). As propriedades Connected/eixos, variáveis Boolean, constantes e expressões compostas não são fontes desta API. Por exemplo, `Pressed(flag)` e `Pressed(Mouse.X)` são erros 13; propriedades desconhecidas geram diagnóstico.

```vb
Dim subidas As Long
subidas = subidas + PressCount(Keyboard.A)
If Released(Mouse.LeftButton) Then Debug.Print("mouse solto")
If HeldDown(Keyboard.A, 0.5) Then Debug.Print("pressão longa")
```

Todas as consultas são estáveis e não consomem bordas. Um toque completo entre capturas pode retornar estado atual False, Pressed=True e Released=True; vários toques são preservados nos contadores. Se um ramo não consultar a borda naquele ciclo, ela não é adiada para quando o ramo executar. Contadores usam inteiro de 64 bits, saturando no máximo em vez de dar wrap.

HeldDown é contínuo depois do limiar, não um pulso; a duração deve ser finita e >= 0. Zero equivale a verificar se a entrada está mantida. A duração usa o timestamp da última subida recebida pelo backend, limitado ao início da execução; uma nova subida após soltura reinicia a pressão. Sincronização de uma nova fonte começa sua observação sem bordas fictícias.

### Relógio congelado por ciclo

| Propriedade | Unidade/contrato |
| --- | --- |
| `System.Elapsed` | Double, segundos desde a primeira captura da execução; primeiro ciclo zero |
| `System.Interval` | Double, segundos reais entre esta captura/início de ciclo e a anterior; primeiro ciclo zero |
| `System.DeltaTimer` | Double, o mesmo intervalo real em milissegundos, com frações; primeiro ciclo zero |
| `System.Cycle` | Inteiro de 64 bits, começando em zero |
| `System.FPS` | Configuração gravável de 0 a 1000; zero indica modo máximo, não FPS medido |

O relógio é monotônico e não depende de alterações da data/hora do Windows. Elapsed, Interval, DeltaTimer e Cycle são somente leitura e conservam o mesmo valor durante todo o ciclo, inclusive em rotinas. System.FPS é configuração e pode ser alterado pelo script. O FPS efetivo permanece no monitor da IDE.

```vb
Dim distancia As Double
Dim velocidade As Double = 10
distancia = distancia + velocidade * System.Interval
```

### Every sem bloquear

```vb
Dim pulsos As Long
If Every(0.25) Then pulsos++
```

- O período é em segundos, deve ser finito e > 0. Argumento inválido gera erro 5; tipos não numéricos conhecidos são erro 13.
- Cada ocorrência no código tem seu próprio histórico, inclusive dentro de Sub/Function. A primeira avaliação inicia a contagem e retorna False.
- Na passagem do prazo, retorna True por aquele ciclo. Períodos perdidos são condensados em um pulso, sem rajada; o próximo prazo conserva a fase do temporizador.
- Repetir a avaliação do mesmo ponto em um For/rotina no mesmo ciclo retorna o mesmo valor. O pulso não é consumido; executar a ação várias vezes nesse For continua sendo responsabilidade do script.
- O argumento de período é avaliado em cada chamada; o estado/resultado do ponto é definido na primeira consulta do ciclo. Mudanças de período são aplicadas na primeira avaliação de um novo ciclo, reiniciando a contagem.
- Se um ponto for pulado por condicionais, sua contagem já iniciada acompanha o relógio; na próxima avaliação pode informar um único pulso. Um ponto nunca avaliado inicia somente quando alcançado.
- Todo histórico é novo ao executar novamente. Retomada de erro no mesmo ciclo conserva o resultado congelado daquele ponto; não há rollback dos históricos temporais.

### Piso de 1 ms e FPS

**Todos os modos, incluindo Ilimitado (1 ms), aguardam pelo menos 1 ms depois de todo o trabalho do ciclo**, incluindo publicação e preparação do monitor. Essa pausa é adicional à execução, de modo que um ciclo pesado não elimina o descanso.

Nas velocidades fixas, o próximo início respeita o maior entre `inicio + periodoFPS` e `fimDoTrabalho + 1 ms`. Um ciclo leve a 60 FPS espera o restante do período de 16,67 ms; um ciclo atrasado ainda faz a pausa mínima. Não há replay/catch-up de ciclos atrasados. Mudanças de velocidade e despertares antecipados recalculam o prazo sem furar o piso; a parada interrompe a espera imediatamente.

O máximo teórico é 1000 ciclos/s antes dos custos de trabalho/agendamento. A frequência real pode ser menor. O limite cooperativo de 50.000 instruções/avaliações e 15 ms continua valendo e não é ocultado por On Error. Não há Sleep bloqueante no script.

O Watch consulta Pressed/Released, contadores, HeldTime e HeldDown sobre o snapshot do monitor, sem modificar o script. Para acompanhar Every, atribua seu resultado/contador a uma variável; o Watch não cria temporizadores. Veja `examples/Tempo_Concorrencia/TempoBordas.spie`.

## Rótulos, GoTo e tratamento de erros

### Rótulos e saltos

```vb
Dim tentativas As Long
Repetir:
    tentativas++
    If tentativas < 3 Then GoTo Repetir
```

- O rótulo é um identificador seguido por `:`, no início de uma linha física, permitindo indentação/comentários antes dele e uma instrução depois dos dois-pontos.
- Nomes ignoram maiúsculas/minúsculas. Cada Loop Principal ou Sub/Function possui seu próprio conjunto de rótulos; referências adiantadas são aceitas e duplicatas na mesma rotina são rejeitadas.
- Rótulos possuem namespace separado de variáveis/constantes. O formatador usa a grafia da declaração nos destinos de GoTo/Resume/On Error.
- GoTo só salta dentro da mesma rotina. Pode permanecer no mesmo bloco ou sair para um ancestral. Não entra em um If/Case/laço nem atravessa ramos irmãos, evitando saltar inicializações de controle.
- Voltar ao cabeçalho de um For o inicializa novamente; sair do laço descarta seu estado de controle.
- `Nome:` no início da linha é um rótulo. Para chamar uma rotina sem argumentos nessa posição, use `Call Nome`, `Nome()` ou uma linha sem os dois-pontos.
- Todo salto consome orçamento; repetição infinita por GoTo continua interrompível.

### On Error e Resume

```vb
Dim divisor As Long
Dim resultado As Double
On Error GoTo Tratar
resultado = 10 / divisor
GoTo Fim

Tratar:
    Debug.Print(Err.Description)
    divisor = 2
    Resume
Fim:
```

| Instrução | Efeito |
| --- | --- |
| `On Error GoTo Rotulo` | Habilita tratador por rótulo na rotina atual |
| `On Error Resume Next` | Continua após a instrução que falhar |
| `On Error GoTo 0` | Desabilita o tratador da rotina atual |
| `Resume` | Repete a instrução que originou a recuperação |
| `Resume Next` | Continua após a instrução que falhou |
| `Resume Rotulo` | Retoma no rótulo indicado, em região compatível com a instrução suspensa |
| `Err.Clear` ou `Err.Clear()` | Limpa as propriedades visíveis de Err |

- O tratador é próprio de **cada chamada**. Não é herdado pelo chamado. Um erro não tratado no chamado sobe ao chamador; este retoma na chamada inteira, não no interior da rotina que já foi encerrada.
- On Error pode ser executado dentro de um bloco, mas seu rótulo de destino deve estar no nível principal da rotina. Assim ele pode receber falhas vindas de qualquer bloco dessa rotina.
- Um tratador por rótulo fica **ativo** até Resume ou a saída da rotina. Um novo erro durante esse período sobe ao próximo chamador com tratador disponível; o mesmo tratador não captura o próprio erro, mesmo após outro On Error.
- Resume restaura a continuação dos blocos e os limites/passos dos For suspensos. Valores de variáveis/arrays, alterações ByRef e logs já executados não são desfeitos. Repetir uma chamada executa uma chamada nova, com novos locais e os efeitos persistentes já realizados.
- Resume Next em uma instrução simples avança para a próxima instrução, inclusive na mesma linha com `:`. Falha no cabeçalho de If/While/Do/For/Select pula a estrutura inteira; falha no pós-teste de Do ou no incremento de For continua após o laço.
- Resume Rotulo pode voltar à região da falha ou sair dela, mas não entrar em outra região. Resume sem um tratador ativo gera erro 20.
- Um GoTo comum não encerra o estado ativo do tratador; use Resume para retomar normalmente.
- On Error e Resume limpam as propriedades visíveis de Err. Err.Clear não destrói a continuação suspensa. Alterar On Error durante um tratador ativo também não destrói essa continuação nem o torna reentrante.
- O Loop Principal começa cada ciclo com tratador e Err limpos. Novas chamadas começam sem tratador; Err conserva o último erro visível até limpeza explícita, On Error, Resume ou o ciclo seguinte.
- Erros de compilação não são capturáveis. Cancelamento, orçamento, recursos esgotados, limite de chamadas e falhas internas graves sempre encerram a execução.

### Err e catálogo estável

As propriedades são somente leitura e também podem ser adicionadas ao Watch:

| Propriedade | Conteúdo |
| --- | --- |
| `Err.Number` | Código; zero quando limpo |
| `Err.Description` | Descrição textual, respeitando String Code |
| `Err.Line` / `Err.Column` | Linha física e coluna da falha original |
| `Err.Document` | Aba de origem: 0=Loop Principal, 1=Funções e Procedimentos |
| `Err.Source` | Nome da rotina de origem, ou `Loop Principal` |

Ao propagar entre chamadas, a origem original é preservada. Depois de limpar Err, linha/coluna são zero e os textos ficam vazios; use Number para distinguir ausência de erro. Os códigos abaixo são convenções estáveis do ScriptPIE, inspiradas em parte no VB6, sem equivalência completa ao seu catálogo:

| Código | Significado | Capturável |
| --- | --- | --- |
| 5 | Argumento/operação inválida | Sim |
| 6 | Overflow aritmético ou de tipo limitado | Sim |
| 9 | Índice fora dos limites | Sim |
| 10 | Array em uso por enumeração/referência/nativo | Sim |
| 11 | Divisão por zero | Sim |
| 13 | Tipo/conversão incompatível | Sim |
| 14 | Limite de tamanho de String | Sim |
| 20 | Resume sem erro ativo | Sim |
| 91 | Valor/array ainda não inicializado ou indisponível | Sim |
| 1005 | Codificação de String inválida/não representável | Sim |
| 28 | Limite de chamadas aninhadas | Não |
| 1001 | Orçamento de instruções/tempo do ciclo | Não |
| 1002 | Execução cancelada | Não |
| 1003 | Limite de recursos, como arrays simultâneos ou mensagens | Não |
| 1004 | Falha interna grave | Não |

### Saídas e IDE

Uma instrução que falha tem suas atribuições de **saída** desfeitas, incluindo as saídas produzidas por uma chamada que propaga erro. Instruções anteriores concluídas permanecem. Se o tratador recuperar o ciclo, suas saídas válidas podem ser publicadas normalmente; um erro não tratado/fatal descarta o ciclo e libera as saídas mantidas pelo aplicativo. Variáveis, arrays e logs não fazem parte desse rollback de saídas.

O snippet **On Error** está habilitado e gera rótulos livres, desvio sobre o tratador e uma retomada explícita. A lista de erros mostra o código numérico junto à descrição e mantém navegação por aba/linha/coluna. Veja `examples/Funcoes_Modulos/ErrosRotulos.spie`: captura uma divisão por zero em Function, preserva origem/linha, retoma no chamador e termina cada ciclo com Resultado=5 e Codigo=11.

## Constantes e arrays

### Const

```vb
Const Ultimo As Long = 15
Const Quantidade = Ultimo + 1
Const Mensagem As String = "pronto"
Dim Valores(0 To Ultimo) As Long
```

- O valor é calculado na compilação. Aceita literais, referências a outras Const, parênteses e operadores; variáveis, entradas de dispositivos, propriedades e chamadas de funções não são expressões constantes.
- `As Tipo` é opcional. Sem ele, o valor infere Boolean, Long, Double ou String. Byte, Short, Integer e Float podem ser escolhidos explicitamente, com as verificações normais de conversão/overflow.
- Const tipada conserva seu tipo na inferência de deslocamentos. Por exemplo, uma Const Byte usa deslocamentos de 8 bits.
- Const do Loop Principal e Const de módulo na aba de rotinas são globais. Dentro de Sub/Function, Const é local à rotina e pode sombrear nomes globais.
- As constantes são disponibilizadas independentemente da execução da linha onde aparecem. Referências adiantadas são aceitas; dependências circulares e resolução aninhada excessiva são rejeitadas.
- Atribuição, incremento/decremento e controle de For não podem alterar uma Const. Passá-la a um parâmetro escalar ByRef produz um temporário, preservando a constante.
- Const também pode ser usada nos valores padrão de Optional e nos limites dos arrays.
- Strings constantes respeitam Option String Code, incluindo conversões estritas e Length/ByteLength.

### Arrays unidimensionais

```vb
Dim Valores(0 To 15) As Long   // 16 elementos
Dim Outros(15) As Byte        // Também de 0 a 15
Dim Centrados(-2 To 2) As Double

Dim i As Long
For i = LBound(Valores) To UBound(Valores)
    Valores(i) = i * 2
Next i
Valores(0)++
Inc Valores(1)
```

- Os limites são expressões constantes inteiras e inclusivas. O limite inferior pode ser negativo; a forma com apenas um limite começa em zero. Não há Option Base implícito.
- Os elementos usam Byte, Short, Integer, Long, Float, Double, Boolean, String ou Type declarado, com os mesmos valores iniciais e conversões das variáveis escalares.
- O índice deve produzir um inteiro; Double/Float, Boolean e String não são convertidos implicitamente em índice, mesmo quando representam um número inteiro.
- Cada acesso verifica os limites e transporta a aba/linha/coluna para o diagnóstico. Falhas não tratadas interrompem o ciclo e descartam saídas parciais.
- Em atribuições indexadas, o índice é avaliado uma vez, antes do lado direito. Incrementos e passagem de um elemento por referência também avaliam o índice uma vez.
- Arrays do Loop Principal são criados quando sua declaração é alcançada e persistem entre ciclos.
- Arrays Dim locais são novos a cada chamada, com valores iniciais disponíveis desde a entrada na rotina. Arrays Static são compartilhados pelas chamadas da mesma rotina e persistem entre ciclos.
- Esta entrega aceita até 16.384 elementos por array e 65.536 elementos simultâneos por Runtime, contando locais, Static e cópias ByVal. Alocação/cópia consome o orçamento cooperativo do ciclo; arrays maiores podem exigir distribuição do trabalho entre ciclos.
- Os valores são atribuídos por elemento. Arrays dinâmicos e ReDim/Preserve estão entregues em docs/DYNAMIC_ARRAYS.md; múltiplas dimensões, atribuição/cópia de um array inteiro por `=` e retorno de arrays continuam como evoluções posteriores.

Consulta de metadados, sempre somente leitura:

| Consulta | Resultado |
| --- | --- |
| `LBound(Valores)` ou `Valores.LowerBound` | Limite inferior |
| `UBound(Valores)` ou `Valores.UpperBound` | Limite superior |
| `Valores.Length` | Quantidade de elementos |
| `Valores.ByteLength` ou `SizeOf(Valores)` | Bytes do buffer fixo numérico/Type |

LBound/UBound recebem um argumento, pois esta versão possui uma dimensão. `Nomes(i).Length` e `Nomes(i).ByteLength` consultam o texto de um elemento String; `Nomes.Length` conta os elementos do array.

### Passagem para Sub/Function

```vb
Sub Alterar(itens() As Long)  // ByRef é o padrão
    itens(LBound(itens))++
End Sub

Sub TrabalharComCopia(ByVal itens() As Long)
    itens(LBound(itens)) = 99
End Sub

Alterar(Valores)
TrabalharComCopia(Valores())
```

- O parâmetro é declarado como `nome() As Tipo`; o tipo dos elementos deve coincidir exatamente.
- ByRef vincula o array original, inclusive quando encaminhado a outra rotina. ByVal cria uma cópia independente, preservando limites e valores; o suporte a ByVal de arrays é uma convenção do ScriptPIE.
- O argumento pode ser `Valores` ou `Valores()`. Parênteses de agrupamento em torno de um array inteiro não substituem ByVal.
- Parâmetros array são obrigatórios; não aceitam Optional nesta versão.
- Um elemento, como `Valores(i)`, pode ser passado a um parâmetro escalar ByRef do mesmo tipo. `Rotina((Valores(i)))` força uma cópia escalar, conforme a regra já existente.

### IDE e exemplo

Os snippets **Const** e **Array** estão habilitados, com nomes livres. A formatação reconhece constantes, parâmetros array, LBound/UBound e propriedades de limites.

O Watch aceita nomes constantes, resumos de arrays, metadados e elementos como `Valores(3)` ou `Valores(Ultimo)`, usando índice literal ou nome escalar inteiro. Também aceita `LBound(Valores)`, `UBound(Valores)` e propriedades de elementos String. Snapshots são cópias independentes do armazenamento do runtime; strings são convertidas somente para apresentação.

Veja `examples/Tipos/ConstantesArrays.spie`: demonstra Const, ByRef/ByVal, Static, limites e strings ANSI. Os valores esperados são Soma=11, Original=2, ValorCopia=99 e Length/ByteLength de Nomes(0)=5; Chamadas cresce a cada ciclo.

## Estruturas de controle

### Select Case

```vb
Select Case valor
    Case 1, 2
        Debug.Print("primeiro grupo")
    Case 3 To 5
        Debug.Print("intervalo inclusivo")
    Case Is >= 10
        Debug.Print("dez ou mais")
    Case Else
        Debug.Print("outros valores")
End Select
```

- O seletor é avaliado **uma única vez** ao entrar no Select.
- Os ramos são examinados na ordem do código. Somente o primeiro correspondente é executado, mesmo quando existem intervalos sobrepostos; não há fall-through.
- Os itens separados por vírgula são alternativas. As expressões são avaliadas da esquerda para a direita até uma corresponder; itens e ramos seguintes não são avaliados.
- `To` inclui os dois limites. Avalia o limite inferior primeiro; o superior só é necessário se o seletor alcançar o inferior.
- `Case Is` aceita `=`, `==`, `<>`, `<`, `>`, `<=` e `>=`.
- As comparações seguem as regras existentes dos operadores, incluindo números, Boolean e String. Strings usam os bytes da codificação selecionada, com comparação sensível a maiúsculas/minúsculas e sem normalização.
- `Case Else` é opcional, único e deve ser o último ramo. Sem correspondência e sem Else, o Select não executa nenhum corpo.
- Ramos vazios são aceitos e não executam o ramo seguinte. Select/If/laços podem ser aninhados no Loop Principal ou em rotinas.

### Do / Loop

| Forma | Teste | Repetição |
| --- | --- | --- |
| `Do While condição … Loop` | Antes do corpo | Enquanto True |
| `Do Until condição … Loop` | Antes do corpo | Enquanto False |
| `Do … Loop While condição` | Depois do corpo | Enquanto True |
| `Do … Loop Until condição` | Depois do corpo | Enquanto False |
| `Do … Loop` | Sem teste | Até uma saída explícita |

```vb
Dim n As Long
n = 0
Do Until n >= 3
    n++
Loop
```

As condições exigem Boolean. O teste é colocado no Do **ou** no Loop; usar os dois é erro. O pré-teste pode executar zero vezes; o pós-teste executa o corpo pelo menos uma vez quando não ocorre saída/erro antes dele.

```vb
Do Until True : Loop          // Zero iterações
Do : Debug.Print("uma") : Loop Until True
```

### Exit Do / Exit For

- `Exit Do` sai do Do mais próximo; `Exit For` sai do For mais próximo.
- A saída atravessa If, Select, While e laços de outro tipo até alcançar seu alvo, dentro da mesma rotina. Não encerra a Sub/Function.
- `Exit For` não executa o incremento de Next; a variável conserva o valor no momento da saída. `Exit Do` não avalia o pós-teste.
- Usar uma saída sem um laço correspondente na mesma rotina é erro de compilação, inclusive se o chamador estiver dentro de um laço.
- `Return`, `Exit Sub` e `Exit Function` continuam encerrando a rotina mesmo quando usados dentro desses blocos.

Todos os laços respeitam cancelamento e orçamento de instruções/tempo, inclusive quando o corpo está vazio. Falhas não tratadas descartam as saídas parciais do ciclo.

### Separador de instruções :

```vb
Dim n As Long : n = 0
Do : n++ : If n = 3 Then Exit Do : Loop
```

O separador pode substituir quebras de linha entre instruções, cabeçalhos e fechamentos de blocos. Dentro de strings, caracteres e comentários, `:` mantém seu conteúdo literal. Os diagnósticos preservam a aba, linha e coluna de cada instrução.

Em um **If curto**, as instruções separadas por `:` até o fim da linha física pertencem ao ramo; `Else` pode introduzir o outro ramo na mesma linha:

```vb
If ativo Then n++ : Debug.Print("ativo") Else n-- : Debug.Print("inativo")
```

Fechamentos de estruturas externas, como `: Loop` e `: Next`, terminam esse ramo curto. Para conter estruturas de controle, use If em bloco. `Then :` inicia a forma em bloco e exige `EndIf`.

Os snippets **Select Case** e **Do / Loop** estão habilitados; o exemplo de Do inclui Exit Do para executar com segurança. Veja `examples/Basico/EstruturasControle.spie`.

## Leitura direta de caracteres — Texto(indice)

`Texto(I)` lê uma unidade da String e retorna uma String independente de comprimento 1: um byte ANSI ou uma unidade UTF-16 de 16 bits. Os índices começam em **1** e terminam em **Len(Texto)**. O terminador externo ao tamanho não é um elemento acessível. NUL dentro dos dados é um elemento normal e pode ser comparado com Chr(0).

```vb
Dim I As Long
Dim Newsize As Long
Newsize = Len(X)
For I = 1 To Len(X)
    If X(I) = Chr(0) Then
        Newsize = I - 1
        Exit For
    EndIf
Next I
```

A inicialização de Newsize mantém o tamanho original se não houver NUL. O laço não altera X nem seu cabeçalho; o usuário pode depois atribuir `X = Left(X, Newsize)`.

O índice deve ser inteiro; tipos incompatíveis geram erro 13. Zero, negativos, String vazia e índices acima de Len geram erro 9. O tamanho é consultado no cabeçalho e somente a unidade solicitada é copiada, sem percorrer/copiar a String inteira. Em Unicode, um par substituto ocupa dois índices, conforme o armazenamento de 16 bits.

A operação é uma leitura; seu resultado pode ser passado como String a funções, inclusive como temporário ByRef. Variáveis, parâmetros, Static e constantes String podem ser indexados. Chamadas de rotina continuam sendo chamadas, inclusive recursão em funções que retornam String. Arrays mantêm seus próprios limites; `Nomes(0)` continua selecionando um elemento de um array String.

**String não possui propriedades ou métodos com ponto:** use Len/LenB e Texto(I). O Watch aceita essas consultas sobre snapshots, sem executar código ou DLL. Exemplo: `examples/Texto/String_Indice.spie`.

## Escrita direta — Texto(indice) = valor

```vb
Dim Texto As String = "ABCD"
Dim Copia As String = Texto
Texto(2) = "x"          // Texto = "AxCD"; Copia = "ABCD"
Texto(4) = Chr(0)       // Len(Texto) continua 4; dados após NUL continuam válidos
```

A escrita substitui **exatamente uma unidade** no armazenamento: um byte ANSI ou uma unidade UTF-16. Não insere/remove dados, não redimensiona e não altera o DWORD de comprimento nem o terminador externo. Um emoji fora do BMP ocupa duas unidades: `Texto(I) = "😀"` não cabe em uma posição Unicode; cada metade pode ser lida/escrita separadamente por índice.

- Destino: variável String gravável, inclusive local, Static ou parâmetro ByRef. Const não pode ser alterada. Propriedades String de objetos continuam sendo valores: copie para uma variável, altere-a e atribua a propriedade.
- Índice: inteiro base 1 até Len(Texto). Zero, negativos, vazio e valores além do limite geram erro 9; tipo não inteiro gera erro 13.
- Valor: String de comprimento exatamente 1. Valor não String gera erro 13; vazio ou mais de uma unidade gera erro 5. Não há conversão implícita de número/literal de caractere numérico.
- Literal ou expressão constante inválida é diagnosticada na compilação. Variável, entrada ou retorno de função é validado em runtime antes da escrita. `Chr(0)` é uma unidade válida.
- A referência ao destino é resolvida, depois o índice é avaliado uma única vez e conferido, antes de avaliar o lado direito uma única vez. Se uma chamada do índice/lado direito substituir a variável String, o limite é verificado novamente sobre o armazenamento atual antes da escrita. Efeitos explícitos da chamada continuam seguindo o contrato normal de variáveis/On Error.
- Falha de validação não escreve bytes parcialmente nem muda o cabeçalho. On Error pode capturar os erros de runtime; erros de compilação não são capturáveis.
- Semântica de valor preservada por copy-on-write: alterar Texto não modifica Copia nem snapshots já armazenados em Regex/Split/Watch. Se o bloco já é exclusivo, escreve diretamente uma unidade, sem copiar todo o payload. ByRef altera a variável original; ByVal preserva a String do chamador.

O resultado da **leitura** Texto(I) continua uma String independente; passá-lo a um parâmetro ByRef não transforma essa leitura em alias de caractere. O Watch só lê índices e Len/LenB, sem executar atribuições.

Exemplo executável: `examples/Texto/String_Escrita.spie`.

## Option String Code

```vb
Option String Code ANSI
// ou
Option String Code Unicode
```

Unicode é o padrão quando a opção é omitida. A opção é global para as duas abas, deve preceder instruções/declarações e pode ser repetida nas duas abas se for igual. Os antigos nomes UTF8/UTF-8, CP1252 e ASCII foram substituídos e geram diagnóstico, sem escolher outra representação silenciosamente.

O código-fonte, os projetos JSON e a interface continuam em UTF-8. A opção controla somente os valores String do script. Literais de caractere numéricos entre aspas simples continuam sendo code points Unicode, independentemente do armazenamento de String.

| Padrão | Unidade armazenada | Len | LenB | Terminador |
|---|---|---|---|---|
| ANSI | 8 bits | quantidade de bytes/unidades | bytes de dados | 00 |
| Unicode | UTF-16 little-endian, 16 bits | quantidade de unidades de 16 bits | duas vezes a quantidade de unidades | 0000 |

ANSI usa a página ANSI do Windows para converter fonte/apresentação; a DELL usa 1252. O Core isolado possui fallback 1252; o backend Windows instala o codec da máquina antes da compilação. O conteúdo ANSI é armazenamento de bytes, inclusive 00..FF; uma página multibyte não transforma Len em contador de caracteres visuais.

Unicode conta unidades UTF-16, não grafemas/code points. `Len("😀")` é 2 e `LenB("😀")` é 4. Left/Right/Mid, índices e busca binária seguem essas unidades. Recortar uma unidade de um par substituto conserva exatamente aquela unidade no armazenamento. A apresentação substitui visualmente unidades isoladas, sem alterar o valor original. Conversões para serviços textuais que exigem texto Unicode válido continuam podendo gerar erro 1005.

Contrato completo do cabeçalho, NUL interno e DLL direto: [STRING_STORAGE.md](STRING_STORAGE.md).

## Funções String BASIC — entrega 5A

O autor escolheu funções globais BASIC. Elas retornam um valor novo e não alteram o argumento original; métodos de transformação com ponto foram descartados como direção da API.

| Função | Resultado e convenção |
| --- | --- |
| `Left(texto, quantidade)` | Primeiros caracteres; quantidade zero retorna vazio e quantidade maior que Len retorna o texto inteiro |
| `Right(texto, quantidade)` | Últimos caracteres, com as mesmas regras de quantidade |
| `Mid(texto, inicio [, quantidade])` | Início em 1; quantidade omitida copia até o fim; início depois do fim retorna vazio |
| `Trim(texto)` / `LTrim(texto)` / `RTrim(texto)` | Removem apenas espaços U+0020 nas extremidades; Tab/CR/LF são preservados |
| `Len(texto)` / `LenB(texto)` | Quantidade de caracteres / bytes na codificação do projeto |
| `LCase(texto)` / `UCase(texto)` | Caixa baixa/alta, com os serviços de texto do Windows na IDE |
| `StrReverse(texto)` | Inverte caracteres completos |
| `InStr([inicio,] texto, procurado [, compare])` | Primeira ocorrência, base 1; ausência retorna 0 |
| `InStrRev(texto, procurado [, inicio [, compare]])` | Última ocorrência cujo fim não ultrapassa inicio; inicio padrão -1 significa fim do texto |
| `StrComp(a, b [, compare])` | Retorna -1, 0 ou 1 |
| `Replace(texto, procurado, substituto [, inicio [, count [, compare]]])` | Substitui ocorrências não sobrepostas; inicio padrão 1, count padrão -1 para todas |
| `Chr(codigo)` / `Asc(texto)` | Caractere / código ANSI Windows-1252 do primeiro caractere |
| `Space(quantidade)` | Repete espaço |
| `String(quantidade, caractere)` | Repete o primeiro caractere de uma String ou o código numérico fornecido |

```vb
Dim texto As String = "  ABCDE  "
Dim limpa As String = Trim(texto)     // ABCDE; texto não muda
Dim trecho As String = Mid(limpa, 2, 3) // BCD
Dim posicao As Long = InStr(1, limpa, "bc", vbTextCompare) // 2
Dim linha As String = trecho & vbTab & Chr(128) & vbCrLf
```

### Opcionais e comportamento BASIC

- As posições de Mid/InStr/InStrRev começam em 1. Contagens/inícios inválidos geram erro 5. Quantidades de Left/Right/Mid não podem ser negativas.
- InStr aceita duas Strings ou a forma com início e duas Strings. Para especificar compare, use a forma com início: `InStr(1, texto, alvo, vbTextCompare)`.
- InStrRev tem ordem própria e recebe inicio depois das duas Strings. Uma ocorrência só serve se o fim dela for menor ou igual ao início especificado.
- String procurada vazia retorna a posição inicial válida em InStr/InStrRev; texto pesquisado vazio ou início além do fim retorna 0.
- Opcionais podem ser omitidos por posições vazias: `Mid(texto, 2,)`, `InStrRev(texto, alvo,,vbTextCompare)` e `Replace(texto, alvo, novo,,,vbTextCompare)`.
- **Replace com início maior que 1 devolve somente o sufixo a partir desse início.** Por exemplo, `Replace("abcabc", "a", "X", 4)` devolve `Xbc`, não `abcXbc`. Procurado vazio ou count zero ainda devolvem esse sufixo; início além do fim devolve vazio.
- `String(5,"ABC")` devolve `AAAAA`; códigos numéricos de caractere usam os 8 bits inferiores, como o BASIC clássico. Caractere vazio é erro 5, inclusive com quantidade zero. Chr, separadamente, exige código 0–255.
- O contrato dos casos de borda foi conferido na documentação VBA/VB6 e com o VBScript do Windows, incluindo busca reversa, Replace, repetição e caracteres ignoráveis em comparação textual.

### Compare e constantes

- `vbBinaryCompare = 0`: comparação binária, padrão quando omitida.
- `vbTextCompare = 1`: comparação textual sem distinção de caixa, usando o locale do usuário no Windows.
- `vbUseCompareOption = -1`: usa o padrão binário atual; a linguagem ainda não possui Option Compare.

A IDE usa os serviços NLS do Windows para buscas textuais, ordenação e caixa, inclusive acentos e equivalências linguísticas. O Core recebe esses serviços por callbacks, sem depender de Windows/Qt; isoladamente usa fallback determinístico ASCII/Latin-1/CP1252. Compare aceita -1, 0 e 1; opções de banco de dados/LCID arbitrário não fazem parte deste contrato.

Constantes String somente leitura disponíveis: `vbCr`, `vbLf`, `vbCrLf`, `vbNewLine` (CRLF), `vbTab`, `vbNullString`, `vbNullChar`, `vbBack`, `vbFormFeed`, `vbVerticalTab`. Elas podem ser usadas em Const e padrões de Optional; não podem ser redefinidas. São codificadas apenas quando referenciadas, respeitando String Code.

### String Code e compatibilidade

- Somente ANSI (unidades de 8 bits) e Unicode (UTF-16, padrão) são padrões de armazenamento. A fonte e o JSON continuam UTF-8.
- Len/Left/Right/Mid e buscas usam unidades do armazenamento: `ação` tem 4 unidades e 4 bytes em ANSI ou 8 bytes em Unicode. Um caractere fora do BMP ocupa duas unidades Unicode.
- LenB consulta o DWORD de bytes de dados. Cabeçalho e terminador não entram no tamanho. NUL interno conta e não corta o conteúdo.
- Chr/Asc conservam a convenção BASIC ANSI 0..255 da página do Windows; o resultado é representado no padrão selecionado. Unicode preserva unidades de 16 bits nas operações posicionais.
- String, Boolean e números continuam separados, sem coerção implícita. Funções não participam de Const/Optional; as constantes vb... podem participar.
- Todas as funções retornam valores e conservam a pureza do argumento, limites e cooperação com orçamento/cancelamento. O limite é 1 MiB de dados por String.
- Declare com String exige padrão compatível em compilação. ByRef escreve no armazenamento original e mantém o tamanho mesmo após um NUL novo. O script trata o retorno explicitamente.

Contrato completo: [STRING_STORAGE.md](STRING_STORAGE.md). Exemplos: `String_BASIC.spie`, `String_ANSI.spie`, `String_Unicode.spie` e os dois exemplos separados de Declare.

## Operadores e conversões — entrega 4

### Inteiros e tipagem

`Short`, `Integer` e `Long` são tipos distintos de 16, 32 e 64 bits com sinal. Byte permanece de 0 a 255, com semântica de 8 bits sem sinal. Esta regra da entrega 6D substitui o alias Integer=Long introduzido na entrega 4.

Boolean, String e números são categorias separadas. Não há conversão implícita entre Boolean e número, nem concatenação implícita de String com número/Boolean. Incompatibilidades conhecidas em operadores/casts são diagnosticadas na compilação, mesmo em um ramo de curto-circuito; tipos de entradas externas não conhecidos estaticamente são conferidos na execução, com erro 13.

### And / Or / Xor / Not

| Operador | Inteiros | Boolean |
| --- | --- | --- |
| And | AND bit a bit | AND lógico, com curto-circuito |
| Or | OR bit a bit | OR lógico, com curto-circuito |
| Xor | XOR bit a bit | Exclusão lógica, avaliando ambos os lados |
| Not | Complemento dos bits | Inversão lógica |

```vb
Dim mascara As Long = 6 And 3       // 2
Dim unido As Long = 6 Or 3          // 7
Dim diferente As Long = 6 Xor 3     // 5
Dim inverso As Byte = Not (Byte)0   // 255
Dim ativo As Boolean = (mascara <> 0) And True
```

- And/Or/Xor inteiros usam a maior largura dos operandos (8/16/32/64 bits); Not conserva a largura do operando. Dois Byte conservam 8 bits sem sinal; mistura com Short/Integer/Long usa o tipo mais largo com sinal.
- Operações inteiras avaliam os dois operandos, mesmo `0 And Funcao()`. Somente And/Or Boolean fazem curto-circuito; Xor sempre avalia ambos.
- Misturar Boolean e inteiro é erro: use `(numero <> 0) And habilitado`.
- O estilo de nomes é inspirado no VB6; o curto-circuito, as larguras e a ausência de coerção Boolean/número são decisões próprias do ScriptPIE.

### Concatenação

```vb
Dim texto As String = "ação: " & "pronto"
texto = "n=" & (String)42 & ", ativo=" & (String)True
```

`&` aceita somente String com String. String + String, número & número, String & número e String & Boolean são erros. Concatenação preserva os bytes de String Code e o limite de 1 MiB.

### Divisão e Mod

```vb
Dim quociente As Long = -9 / 2       // -4
Dim resto As Long = -9 Mod 2         // -1
Dim recebido As Double = 9 / 2       // 4.0: o destino não muda a operação
Dim real As Double = (Double)9 / (Double)2  // 4.5
```

- Inteiro / inteiro produz inteiro de 64 bits, truncado em direção a zero. Mod só recebe inteiros; o resto não nulo tem o sinal do dividendo e magnitude menor que a do divisor.
- Quando o quociente é representável, vale `a = (a / b) * b + (a Mod b)`.
- Divisor zero gera erro 11 em / e Mod. O mínimo de 64 bits dividido por -1 gera overflow 6; seu Mod por -1 é zero, calculado sem operação indefinida em C++.
- Se houver operando Float/Double, / faz divisão real. A promoção numérica já existente foi conservada para operações aritméticas entre inteiros e reais; os casts acima tornam a intenção explícita.
- Aritmética entre inteiros promove para Long de 64 bits. Atribuir de volta a Byte/Short/Integer confere a faixa do destino. Overflow inteiro é erro 6, não wrap.

### Casts explícitos

A forma é `(Tipo)expressao`, com os tipos Byte, Short, Integer, Long, Float, Double, Boolean e String:

- Cast numérico avalia o operando uma vez. Inteiro para real pode perder precisão em valores grandes; Float arredonda para a precisão de 32 bits.
- Cast de real para Short/Integer/Long/Byte trunca em direção a zero e verifica os limites. Atribuição/conversão implícita para inteiro continua rejeitando frações.
- `(String)` formata inteiros, reais e Boolean explicitamente. Boolean produz `True`/`False`; real usa ponto decimal e precisão de round-trip de Double. Cast de String para String preserva a codificação.
- `(Boolean)` só aceita Boolean. Converter número em condição exige comparação; casts de Boolean para número não são oferecidos. String para número funciona nos casts numéricos estritos e em Val, conforme [NUMERIC_TEXT.md](NUMERIC_TEXT.md).
- Um cast em argumento ByRef produz um temporário. Short/Integer/Long sem cast exigem correspondência exata para compartilhar a mesma referência.
- Casts e operadores também funcionam em expressões constantes e padrões de Optional.

### Deslocamentos e precedência

- `<<` e `>>` seguem a largura do operando esquerdo: Byte de 8, Short de 16, Integer de 32 ou Long de 64 bits, inclusive parâmetros, retornos, elementos e casts.
- `>>` preserva o sinal em Short/Integer/Long e preenche zeros em Byte. `<<` descarta bits além da largura. Contagens válidas são 0–7, 0–15, 0–31 ou 0–63.
- Literais inteiros são de 64 bits. O bit de sinal é 15 em Short, 31 em Integer e 63 em Long; o tipo do destino não muda a largura da expressão.
- Da maior para a menor precedência: sinais unários/casts; * e /; Mod; + e -; << e >>; &; comparações; Not; And; Or; Xor. Operadores binários da mesma precedência associam à esquerda.
- `Not a = 0` significa `Not (a = 0)`, como no VB6. Use `(Not a) >> 1` para deslocar um complemento inteiro.

### Migração e exemplo

Scripts das entregas anteriores devem trocar AND inteiro `a & b` por `a And b`, concatenação `s + t` por `s & t` e usar cast/operando real quando esperavam divisão real de dois inteiros. Na entrega 6D, Integer voltou a ter limite/sinal de 32 bits e Short acrescenta 16 bits. Os exemplos distribuídos foram atualizados; a sessão do usuário é preservada sem reescrita automática.

Veja `examples/Basico/Operadores.spie` e `examples/Basico/Deslocamentos.spie`. Layouts de Type e larguras fixas estão disponíveis na entrega 6D; veja docs/BINARY_LAYOUT.md para packing, endian e a prova de ABI com DLL.

## Sub e Function

Declare as rotinas na aba **Funções e Procedimentos**. Todas as declarações são analisadas em conjunto com o loop, permitindo chamadas antes da definição no texto e chamadas entre rotinas. Parâmetros e retorno de Function exigem `As Tipo`; Sub não possui retorno de valor.

```vb
Sub Somar(valor As Long, Optional ByVal passo As Long = 1)
    valor = valor + passo
End Sub

Function Multiplicar(ByVal valor As Double, Optional ByVal fator As Double = 2) As Double
    Multiplicar = valor * fator
    Exit Function
End Function

Function Quadrado(ByVal valor As Double) As Double
    Return valor * valor
End Function
```

No Loop Principal:

```vb
Dim contador As Long
Dim resultado As Double
Somar(contador)             // ByRef implícito: modifica contador; passo usa 1
Call Somar(contador, 2)     // Forma com Call
Somar contador, 3           // Forma sem parênteses
resultado = Multiplicar(contador)
```

### Passagem de parâmetros

- **ByRef é o padrão.** Uma variável simples é vinculada ao armazenamento do chamador; alterações são visíveis imediatamente, inclusive ao encaminhar a referência para outra rotina.
- Para vincular uma variável por referência, o tipo deve coincidir com o do parâmetro. Short, Integer, Long, Byte, Float, Double, Boolean, String e cada Type são distintos.
- **ByVal** recebe uma cópia, convertida pelas regras normais do tipo de destino.
- Literais, expressões e propriedades de entrada são avaliados em um temporário tipado quando o parâmetro é ByRef. Alterar esse temporário não modifica a entrada física nem publica uma saída. `Rotina((variavel))` também força avaliação em uma cópia e permite conversão.
- Os argumentos são avaliados da esquerda para a direita. Uma variável passada duas vezes por ByRef continua sendo o mesmo armazenamento.

### Optional

- Todo parâmetro Optional exige `= valorPadrao`, e todos os opcionais vêm depois dos obrigatórios.
- O padrão é uma expressão constante compatível com o tipo: literal, sinal, parênteses ou combinação de operadores. Não depende de variáveis nem chamadas de funções.
- É possível omitir argumentos finais ou usar posições vazias: `Funcao()`, `Funcao(, 2)` e `Funcao(1,)`, desde que os parâmetros omitidos sejam opcionais.
- Cada argumento opcional omitido recebe seu próprio temporário, mesmo no modo ByRef; alterar o parâmetro não altera o padrão das chamadas seguintes.

### Retorno e estado

- `Return valor` atribui o resultado e sai imediatamente da Function.
- `NomeDaFuncao = valor` altera o resultado sem sair; `Exit Function` devolve o resultado atual. Chegar a End Function tem o mesmo efeito. Sem atribuição, retorna o valor inicial do tipo.
- `Return` sem expressão devolve o resultado atual da Function ou encerra uma Sub. `Exit Sub` encerra a Sub. Retornar valor de Sub ou usar Exit do tipo errado é erro.
- `Dim` local possui armazenamento novo a cada chamada; `Static` possui armazenamento compartilhado pelas chamadas da mesma rotina durante uma execução. O inicializador é executado uma vez quando a declaração é alcançada. Rotinas diferentes têm estados Static independentes.
- O resultado da Function é reinicializado a cada chamada. Parâmetros e locais podem sombrear globais. Variáveis do Loop Principal continuam persistentes e são acessíveis depois de sua inicialização.
- Recursão usa quadros independentes, com limite de 32 chamadas aninhadas e o mesmo orçamento de instruções/tempo do ciclo. Erros não tratados em rotinas interrompem a execução, descartam as saídas parciais e indicam a aba e a linha corretas.

Os snippets Function/Sub adicionam declarações ao final da aba própria. IF/FOR/WHILE/SELECT/DO também podem ser inseridos no corpo das rotinas. Veja `examples/Funcoes_Modulos/Funcoes.spie`.

## Formatação automática no estilo VB6

Ao sair de uma linha, o editor normaliza o texto sem exigir que o script esteja completo ou executável:

- Palavras da linguagem recebem a grafia canônica: `Dim`, `As`, `Long`, `If`, `Then`, `EndIf`, `Function`, `Static`, `Return`, `Inc`, `Dec`, etc.
- Objetos, funções e propriedades nativas usam nomes como `Keyboard.Space`, `Joystick1.Button1`, `Debug.Print` e `DeadZone`.
- Variáveis, constantes, funções e parâmetros do usuário seguem a grafia das declarações. A consulta abrange as duas abas e distingue parâmetros/locais de funções diferentes. A declaração mantém a escrita escolhida pelo usuário.
- A indentação inicial é preservada; cada Tab de indentação vira quatro espaços. Os separadores entre tokens viram um espaço, salvo as regras de pontuação.
- Vírgula sem espaço antes e com um depois. Parênteses sem espaços internos. Chamadas usam `Abs(x)`; agrupamentos após palavras como If usam `If (x > 0) Then`.
- Após `)` há um espaço quando vem uma palavra ou operador, exceto em casts, normalizados como `(Double)valor` e `(Long)-1`. Não há espaço antes de `)`, `,`, `.`, `:` ou operadores pós-fixados, nem espaços acrescentados no fim da linha.
- Operadores binários `=`, `+`, `-`, `*`, `/`, `&` e comparações ficam entre espaços. Sinais unários permanecem junto ao operando: `-1`, `-x`, `-(x + 1)`. `x++` e `x--` continuam juntos.
- Strings, caracteres e conteúdo dos comentários são preservados, incluindo espaços, maiúsculas/minúsculas e comentários de bloco não fechados.
- Tab indenta quatro espaços; com seleção, indenta as linhas selecionadas. Shift+Tab remove um nível. Na colagem de várias linhas, as linhas concluídas são normalizadas e a última aguarda a saída do cursor.
- Ctrl+Z/Ctrl+Y desfazem/refazem a formatação. Não são alterados scripts bloqueados durante a execução.

Use **Ctrl+Shift+F** na aba desejada para normalizar código já existente, inclusive referências após mudar a grafia de uma declaração. O editor altera apresentação; o runtime continua resolvendo nomes sem distinguir maiúsculas/minúsculas.

Exemplo: `MEUVALOR=max ( x ,y )+1` vira `MeuValor = Max(x, y) + 1` quando existe uma declaração `Dim MeuValor As Double`.

## Incremento e decremento

```vb
dim x as long = 0
x++           // Equivale a x = x + 1
x--           // Equivale a x = x - 1
Inc x         // Outra forma de x++
Dec x         // Outra forma de x--

if Keyboard.A then x++
if Keyboard.B then Dec x
```

As quatro formas são instruções independentes, separadas por quebras de linha ou `:`; também podem aparecer em IF curto. Aceitam variáveis declaradas como Byte, Integer, Long, Float e Double, com as mesmas conversões, precisão e verificação de overflow das atribuições comuns. O valor muda em exatamente uma unidade segundo a aritmética do tipo; frações são preservadas em Float/Double, sujeitas à precisão IEEE-754.

Nomes e comandos ignoram maiúsculas/minúsculas. `Inc` e `Dec` são palavras-chave. Propriedades de dispositivos, literais, Boolean e String não são destinos válidos para esses comandos.

Nesta etapa, o resultado de `x++`/`x--` não pode ser usado dentro de uma expressão, como em `y = x++`, e não há forma prefixada `++x`/`--x`. O incremento modifica a variável e não produz um valor de expressão. Overflow gera erro 6 na linha correspondente; se não tratado, interrompe o ciclo e descarta suas saídas.

Veja `examples/Basico/Incrementos.spie` para um exemplo executável.

## Regras de execução

Decisões confirmadas pelo autor durante a primeira implementação:

1. Cada ciclo começa com teclas/botões de saída soltos. O que não for atribuído será liberado.
2. A última atribuição ao mesmo destino vence.
3. `Mouse.X` e `Mouse.Y` representam deslocamento relativo por ciclo. Na leitura, retornam o deslocamento físico acumulado no intervalo.

Outras convenções do protótipo, sujeitas a revisão:

- Eixos SDL normalizados em -1 a +1; nomes X/Y/Z/Rx/Ry/Rz correspondem aos seis primeiros eixos brutos, sem interpretação específica de fabricante. `Axis1...` também estão disponíveis.
- `Button1` é o primeiro botão bruto. POV usa a máscara de direções SDL; zero é neutro.
- Slots JoystickN são atribuídos por ordem de descoberta durante a sessão. Slots desconectados permanecem neutros; uma reconexão pode receber novo número. Não há ainda identificação persistente entre sessões.
- Referências a slots ausentes leem false/zero. Verifique `.Connected` para distinguir ausência de estado neutro.
- Teclas/botões exigem Boolean; condições usam Boolean. Não existe coerção implícita Boolean/número.
- `Keyboard.Shift`, `.Ctrl` e `.Alt` são agregados de leitura. Para saídas use `LeftShift`, `RightShift`, `LeftCtrl`, etc.
- Nomes e palavras-chave ignoram maiúsculas/minúsculas. Atribuição usa `=`; dentro de expressões, `=` e `==` comparam igualdade.
- `/` entre inteiros produz inteiro; com operando real produz real. Mod é inteiro. Inteiros conservam precisão em operações inteiras; overflow é erro. Conversão implícita para inteiro rejeita frações; cast explícito trunca e verifica limites. Misturar inteiro e ponto flutuante pode perder precisão.
- Strings concatenam exclusivamente com `&` entre strings. Aspas duplas dentro de uma string são duplicadas. Caracteres entre aspas simples são code points Unicode numéricos.
- `//` e `/* ... */` são comentários; bloco não fechado comenta até o fim do arquivo.
- Mouse wheel: 1 representa um passo de roda (120 unidades Windows). Frações de movimento/rolagem são acumuladas entre ciclos e convertidas em unidades inteiras ao publicar; os acumuladores são limpos ao parar.
- Há limite de 50.000 avaliações/instruções e orçamento cooperativo de 15 ms por ciclo. Todos os modos respeitam pausa mínima de 1 ms após o trabalho; o modo máximo não usa um laço ocupado com yield.
- Ao parar, fechar a janela, desconectar um dispositivo de entrada ou ocorrer erro não tratado/fatal, as saídas mantidas pelo aplicativo são liberadas. Um ciclo com erro não tratado não publica saídas parciais.

Raw Input separa a entrada física dos eventos sintéticos do aplicativo. SendInput acrescenta eventos ao sistema: não impede que a entrada física original também chegue ao aplicativo de destino. Aplicativos com privilégios superiores ou com tratamento próprio de entrada podem não aceitar as saídas.

## Desenvolvimento na DELL

Dependências portáteis: Qt 6.8.3, MinGW 13.1.0 correspondente e SDL 3.4.20, em `.deps/`.

```text
C:\Python314\python.exe scripts\bootstrap.py
C:\Python314\python.exe scripts\build.py
C:\Python314\python.exe scripts\verify.py
C:\Python314\python.exe scripts\package.py
```

O script de compilação utiliza CMake e Ninja de `C:\MinGW_64\bin`. Bootstrap usa o 7-Zip do LegacyBridge; esses caminhos são de desenvolvimento, não dependências da distribuição.

Depois de compilar, `scripts/verify.py` prepara o runtime portátil em `build/bin`, executa todos os testes registrados no CTest e roda o smoke test da IDE. Os resultados são gravados em `build/verification.json` e, para os testes do CTest, também em `build/verification-ctest.xml`.

O teste do backend observa eventos reais de F24 por SendInput e utiliza um joystick virtual interno ao SDL para verificar eixos, botões e hotplug; isso não instala um gamepad virtual no Windows.

## Organização

- `src/Core`: linguagem e runtime C++ sem dependência de Windows/Qt.
- `src/Devices`: contrato de dispositivos e saídas.
- `src/Platform.Windows`: Raw Input, SDL3 e SendInput.
- `src/IDE`: interface Qt e integração do agendador.

O Core pode ser compilado isoladamente com `-DSCRIPTPIE_BUILD_IDE=OFF`. Novos sistemas e backends entram por esse contrato.
