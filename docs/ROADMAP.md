# ScriptPIE — estado e pendências

## Propriedades do Projeto — formato `.spie` v3

- **Geral:** nome, função e descrição. **Dependências:** seleção de `.spi` e `.spx`, resolução local/global e impressão digital SHA-256 de até 10 MB por arquivo.
- O mesmo plano alimenta IDE, assistência, runtime standalone e exportação. Ausência ou invalidez bloqueiam; conteúdo divergente e verificação indisponível são avisos. Os leitores v1/v2 foram retirados e os exemplos distribuídos usam v3.
- Contratos atuais: [formato do projeto](PROJECT_FORMAT.md) e [código e dependências](PROJECT_CODE.md). O objeto BASIC `Project` fica para outra etapa.

Estado da árvore de desenvolvimento conferido na DELL em 06/12/2026.

**`VirtualJoy` está na árvore de desenvolvimento.** Veja a [API do objeto](JOYSTICK_OUTPUT_DESIGN.md) e o estado da verificação no fim deste documento.

Refinamento 7B: FPS 30/60/90/120/Máximo com persistência compatível, listas sob os campos, busca com X legível e painel inferior compacto da coluna de código. Contrato em IDE_LAYOUT.md.

A ordem abaixo é uma recomendação de implementação. Os itens marcados como proposta ou decisão aberta não são requisitos novos já aprovados. Cada etapa deve continuar compilável, verificável e demonstrável.

Para a proposta de integração com dados, desktop e rede, veja [Objetos integrados](BUILTIN_OBJECTS_ROADMAP.md).

## Regra de desenvolvimento: sem legado

ScriptPIE é uma linguagem nova com uma IDE nova. Não há obrigação de manter compatibilidade com scripts, formatos de arquivo, interfaces, manifestos ou ABI das versões de desenvolvimento anteriores. Ao mudar um contrato, vale simplificar a implementação e atualizar os exemplos, os testes e a documentação para a versão corrente.

## Regra de versionamento (`MAJOR.MINOR.PATCH`) — 06/12/2026

- **`MAJOR`**: mudança de linguagem ou forma de trabalhar (zera `MINOR` e `PATCH`).
- **`MINOR`**: cada objeto novo adicionado (zera `PATCH`).
- **`PATCH`**: cada compilação concluída com sucesso (`scripts/build.py` incrementa automaticamente sem forçar rebuild global).
- Fonte única no arquivo `VERSION` na raiz, refletida em `System.Version`, no recurso Win32 `.rc` do `ScriptPIE.exe`, na IDE e nos scripts de pacote (`scripts/package.py` / `scripts/check_portable.py`). Ver [VERSIONING.md](VERSIONING.md).

## Revisão de projeto — 02/12/2026

- **Funções e Procedimentos** sem combos, exportação `.spi` e botão **Novo projeto**.
- `#Include` usa `.spi` na pasta `Include`. `#Library` usa `.spx` e DLL em `Library`, com `Enum`, `Module`, `Optional`, `Function`, `Sub`, `Object` (`Instantiable`/`Default`/`Singleton`), `StringCode` e suporte dinâmico na IDE (autocompletar, formatação e ajuda). Veja [o contrato atual](PROJECT_CODE.md).
- `Filter`, `Mahony`, `Madgwick` (`Library/dsp.dll`), `Regex` (`Library/regex.dll`), `Http` (`Library/http.dll`, WinHTTP nativo sem `Qt6::Network`) e `Profile` (`Library/profile.dll`, com a ABI de arrays `SPX/1`: entrada zero-copy `(T*, count)` e retorno `As T()`) foram migrados para extensões nativas. O pacote portátil já inclui as DLLs e os manifestos; cada extensão usada exige seu `#Library "Nome.spx"` na Inicialização, sem fallback para uma implementação embutida.

## Entrega portátil 0.1.0 — 06/12/2026

- Pacotes atuais em `dist`: `ScriptPIE-0.1.0-win-x64-20261206.zip` e `ScriptPIE-0.1.0-src-20261206.zip`, ambos com SHA-256 conferido.
- Verificação registrada na DELL em 06/12: 71 testes no CTest (incluindo `joystick_core`, `xinput_core`, `xinput_windows`, `virtualjoy`, `ffb_output`, `windows_backend`, `ide_assistance`, `editor_formatting`), sem falhas nem testes ignorados, e smoke test da IDE aprovado. Relatórios em `build/verification-ctest.xml` e `build/verification.json`; o JSON também acompanha a distribuição em `docs/verification.json`.
- Hardware físico verificado na DELL: controle `GreenAsia Inc. USB Joystick` (`0E8F:0003`) com `GaJoyFF.dll` x64 via `Joystick.FFB`, malha fechada DirectInput → vJoy 2.1.9 (`--vjoy-loopback`), `Mouse` absoluto/relativo/roda (`--absolute-mouse`) e provedor nativo `XInput` (`xinput1_4.dll`).
- Novidades consolidadas nesta entrega: Force Feedback físico (`Joystick.HasFFB` / `Joystick.FFB`), `Mouse` com `X`/`Y`/`CursorPosX`/`CursorPosY`/`DeltaX`/`DeltaY`/`Wheel`/`WheelUp`/`WheelDown`, modelo unificado `Joystick` + `VirtualJoy` com `Attach`/`Detach`/`Attached` (instância padrão auto-attached + `As New`, sem `Joystick1..N`), e objeto `XInput` físico (`1..4`, Y padronizado, 15 botões temporais, vibração persistente `LeftMotor`/`RightMotor` e bateria).
- Supressão de entrada física de teclado (`Keyboard.Block`/`Unblock`/`BlockAll`/`UnblockAll`/`IsBlocked`/`BlockedKeys`) implementada em user-mode (`WH_KEYBOARD_LL` sob demanda, sem autobloqueio das saídas `SendInput` do ScriptPIE e com parada de emergência `F12`/`Ctrl+Alt+F12` preservada). Veja [KEYBOARD_BLOCK_API.md](KEYBOARD_BLOCK_API.md) e `examples/Keyboard_Block.spie`.
- Objeto `Bluetooth` (`1.1.x`): API nativa Windows via `bthprops.cpl` dinâmico, `PairWiimote("Auto")` com PIN binário automático (**SYNC** permanente e **1+2** temporário) + ativação HID, correção completa do `WindowsWiimote.cpp`/`WindowsHid.cpp` para Bluetooth nativo (Original `0x0306`, `-TR` `0x0330` e clones), e assistente Gui + volante vJoy em `examples/Wiimote_Bluetooth_Volante.spie`. Veja [BLUETOOTH_API.md](BLUETOOTH_API.md).
- Objetos `Audio` + `Sound` e enum `AudioWave` (`1.2.0`): controle de áudio do Windows via Core Audio / WASAPI (`Volume`, `Muted`, `Peak`, `DeviceName`, `MicVolume`, `MicMuted`, `MicPeak`, `MicDeviceName`, mixer por aplicativo `AppVolume`/`SetAppVolume`/`AppMuted`/`SetAppMuted` por executável ou PID), reprodução polifônica em thread dedicada (`Audio.Play`, `Audio.Beep`, `Audio.PlayPCM`, `Audio.StopAll`) e instâncias `As New Sound` com `Load` (WAV PCM 8/16/24/32/Float32 + MP3/M4A/WMA/FLAC via Windows Media Foundation dinâmico), `LoadPCM`, `Play(Looping)`, `Pause`, `Resume`, `Stop`, `Close`, `Volume`, `Pan`, `Speed` (`0.25..4.0`) e `Position`. Veja [AUDIO_API.md](AUDIO_API.md) e `examples/Audio_Controle.spie`.
- Extensão `Speech` (`1.3.0`, `#Library "Speech.spx"`) + hook opcional `Cycle "..."` no `SPX/1`: síntese de voz neural offline (`sherpa-onnx` v1.13.8 + vozes Piper VITS 22 kHz `pt_BR-faber-medium` e `en_US-lessac-medium`) e reconhecimento de voz offline em tempo real (`Vosk` v0.3.45 + modelos `pt-BR` e `en-US` com gramática fechada, `Said`, `HasNewText`, `PartialText`, `SaveWav` e `RecognizeWav`), distribuídos em pacote de voz separado e pacote completo. Veja [SPEECH_API.md](SPEECH_API.md) e `examples/Speech_Voz.spie`.
- O executável da pasta portátil tem o mesmo SHA-256 do executável em `build/bin`.
- A entrega de 04/12 (`ScriptPIE-0.1.0-win-x64-20261204.zip` e `ScriptPIE-0.1.0-src-20261204.zip`) permanece em `dist` como referência anterior.
- A [prévia de 23/11](PREVIEW_2026-11-23.md) fica como referência histórica.

## Retomada — 28/11/2026

- O código atual inclui [módulos, classes, definições locais e coleções tipadas](PROJECT_CODE.md), além de [`Enum`](ENUM.md), [integrações com dados e HTTP](BUILTIN_OBJECTS_ROADMAP.md) e [workers BASIC](THREADS_DESIGN.md).
- `scripts/verify.py` agora usa o registro do CTest e mantém o smoke test da IDE. O relatório JSON continua sendo o insumo do empacotamento; o XML do CTest fica também em `build/verification-ctest.xml`.
- A suíte `project_sources` voltou a exercitar o erro 11 em execução e a destruição de objetos. O compilador voltou a aceitar membros de `Enum` em destinos inteiros com a mesma checagem de faixa de um literal; overflow mantém o destino intacto.

**Resolvido (estabilização de `http_integration`):** a migração de `Http` para biblioteca SPX independente (`Library/http.dll` sobre WinHTTP nativo) e da suíte `http_integration` para fixture loopback WinSock2 eliminou `Qt6::Network` e o travamento/falha no encerramento do processo.

## Base já disponível

- [x] IDE Windows portátil, com layout baseado na imagem de referência.
- [x] Inicialização, Loop Principal e Funções/Procedimentos, Executar/Parar, FPS, Watch, log e erros por aba/linha.
- [x] Inicialização executa uma vez; `Public`/`Public Const` compartilham dados; escopo privado de Loop e rotinas nos projetos v2. F8 para antes da primeira instrução. Ver [INITIALIZATION.md](INITIALIZATION.md).
- [x] Teclado/mouse por Raw Input, controles por SDL3 e saídas por SendInput.
- [x] Snapshot de entradas, saídas consolidadas, liberação ao parar/falhar/desconectar.
- [x] AST analisada ao iniciar, cancelamento e orçamento de execução por ciclo.
- [x] No Loop v2, `Dim` é temporário por ciclo e `Static` conserva o estado privado; tipos Byte, Short, Integer, Long, Float, Double, Boolean e String.
- [x] `If` curto e `If` em bloco com `ElseIf`, `Else` opcional e fechamento `End If` ou `EndIf`.
- [x] FOR/NEXT com STEP e WHILE/WEND.
- [x] Select Case com alternativas, intervalos inclusivos, Is e Case Else.
- [x] Do/Loop com pre/pos-teste, Exit Do/For e separador :.
- [x] Const tipada/inferida, global/de modulo ou local, com expressoes constantes e imutabilidade.
- [x] Arrays unidimensionais tipados, ByRef/ByVal, locais/Static e Watch indexado.
- [x] Rótulos/GoTo, On Error, Resume, Err e catálogo estável, com retomada e proteção das saídas.
- [x] Short16/Integer32/Long64 distintos, And/Or/Xor/Not tipados, concatenação &, divisão inteira/Mod e casts explícitos.
- [x] Arrays numéricos contíguos, Type packed/aninhado, SizeOf/OffsetOf e bytes little/big-endian.
- [x] Funções globais BASIC de String, NLS/codificação, constantes vb... e exemplo dedicado.
- [x] Bordas/contadores físicos, tempo de pressão, Every, relógio por snapshot e pausa mínima de 1 ms.
- [x] Constantes matemáticas, trigonometria/potências/logaritmos/arredondamento e Map/Lerp/Wrap/WrapAngle/AngleDelta.
- [x] Sub/Function; ByRef padrão, ByVal, Optional com padrão obrigatório.
- [x] Locais, Static, Return, retorno pelo nome, Exit Sub/Function e recursão limitada.
- [x] X++/X--, Inc/Dec e deslocamentos << / >>.
- [x] Operadores atuais: And/Or/Xor/Not tipados e concatenação String & String, conforme a entrega 4.
- [x] Abs, Min, Max, Clamp e DeadZone.
- [x] Option String Code ANSI/Unicode (UTF-16 padrão), cabeçalho DWORD, terminador e Len/LenB.
- [x] ANSI preserva unidades 00..FF; Unicode preserva unidades UTF-16, incluindo NUL interno. DLL ByRef escreve diretamente sem encurtar a String.
- [x] Formatação ao sair da linha e Ctrl+Shift+F, com grafia das declarações.
- [x] Projeto .spie versão 1 consolidado e recuperação da sessão.

## 1. Entregue — estruturas de controle

Implementado e verificado em 10/11/2026:

- [x] Select Case / End Select.
- [x] Case com valor simples e vários valores: Case 1, 2, 3.
- [x] Intervalos: Case 1 To 5.
- [x] Comparações: Case Is >= 10.
- [x] Case Else e aninhamento de Select/If/laços.
- [x] Avaliar o seletor uma vez e executar somente o primeiro Case correspondente, sem fall-through.
- [x] Do / Loop.
- [x] Do While condição / Loop: testa antes.
- [x] Do Until condição / Loop: testa antes.
- [x] Do / Loop While condição: testa depois.
- [x] Do / Loop Until condição: testa depois.
- [x] Exit Do e Exit For, saindo da estrutura correta mesmo com blocos aninhados.
- [x] Separador : entre instruções, preservando a posição de cada instrução na mesma linha.
- [x] Snippets Select e Do/Loop, realce, formatação e exemplos correspondentes.

Regressão: 141 verificações próprias de controle, 138 de editor/formatação e todas as demais suites passaram. O teste integrado também executa os novos snippets, carrega examples/EstruturasControle.spie, confere Watch e navegação para coluna após :.

Refinamento do `If` em bloco:

- [x] `ElseIf` testa cada condição só se as anteriores forem falsas e executa no máximo um ramo. O cabeçalho aceita breakpoint; o passo só o visita se a condição for avaliada.
- [x] `End If` é alternativa a `EndIf`. Realce, formatação, ajuda e exemplo em `examples/If_ElseIf.spie`.

Critérios verificados nesta entrega:

- Do Until True não executa o corpo; Do ... Loop Until True executa uma vez.
- Do Until True : Loop é aceito depois de implementar o separador.
- Laços infinitos continuam canceláveis e limitados pelo orçamento.
- Exit Do/For não encerra acidentalmente uma Sub/Function.
- Return e Exit Function continuam funcionando dentro dos novos blocos.
- Casos sobrepostos executam somente o primeiro ramo correspondente.
- Erros indicam a aba/linha/coluna da instrução, inclusive em linhas com :.

## 2. Entregue — constantes e arrays

Implementado e verificado em 10/11/2026:

- [x] Const, incluindo constantes tipadas e expressões constantes.
- [x] Imutabilidade e diagnóstico de tentativa de alteração de Const.
- [x] Primeira versão de arrays unidimensionais tipados: Dim x(0 To 15) As Long.
- [x] Leitura/atribuição por índice e validação dos limites.
- [x] Persistência dos arrays do loop entre ciclos.
- [x] Arrays locais e Static em Sub/Function.
- [x] LBound/UBound e propriedades LowerBound/UpperBound/Length.
- [x] Parâmetros array ByRef por padrão e ByVal com cópia independente, preservando limites.
- [x] Snippets Const/Array, formatação, exemplo e Watch indexado com snapshots independentes.

Verificação: 169 casos de Const/arrays, 154 de editor/formatação e todas as demais suites passaram. O teste integrado carrega examples/ConstantesArrays.spie, confere ByRef/ByVal/Static, metadados, Watch CP1252 e diagnósticos de imutabilidade/limites. As convenções completas estão no README e em DECISIONS.md.

Arrays dinâmicos, limites de ReDim em runtime, Preserve, For Each e retorno de arrays unidimensionais (`As Tipo()` ou `As Tipo(início To fim)`) estão descritos em DYNAMIC_ARRAYS.md. Multidimensionais continuam para decisão posterior.

## 3. Entregue — rótulos, saltos e tratamento de erros

Implementado e verificado em 10/11/2026:

- [x] Rótulos e GoTo restritos ao loop principal ou à mesma rotina.
- [x] Rejeitar saltos entre rotinas e entradas em regiões de controle inválidas.
- [x] On Error GoTo Rotulo.
- [x] On Error Resume Next e On Error GoTo 0.
- [x] Resume, Resume Next e Resume Rotulo, preservando a continuação e os metadados de For.
- [x] Err.Number/Description/Line/Column/Document/Source, somente leitura, e Err.Clear.
- [x] Catálogo estável de erros e propagação com origem preservada entre chamadas.
- [x] Erro em tratador ativo sobe ao chamador, sem reentrância no mesmo tratador.
- [x] Snippet On Error, nomes de rótulos livres, formatação por escopo, Watch e exemplo ErrosRotulos.spie.
- [x] Rollback das saídas da instrução/chamada que falha; descarte do ciclo em erro não tratado/fatal.

Verificação: 96 casos próprios de rótulos/erros e 170 de editor/formatação, além de todas as regressões e do teste integrado da IDE. O exemplo confirma recuperação de erro em Function, origem por aba/linha, Resume no chamador, Err no Watch e exibição de código fatal 1001.

Cancelamento, orçamento excedido e falhas internas graves devem continuar encerrando a execução; não podem ser ocultados por um tratador que provoque repetição infinita.

## 4. Entregue — operadores e conversões

Implementado e verificado em 10/11/2026:

- [x] Integer e Long como aliases de inteiro com sinal de 64 bits; Byte de 8 bits sem sinal.
- [x] And/Or/Xor/Not bit a bit em inteiros e lógicos em Boolean, rejeitando mistura Boolean/inteiro.
- [x] Curto-circuito em And/Or booleanos; avaliação completa nas operações inteiras e em Xor.
- [x] & exclusivo para String com String; String + String e concatenação implícita com números/Boolean são erros.
- [x] Divisão inteira truncada em direção a zero e Mod com identidade/sinal do dividendo, conferindo zero/overflow.
- [x] Divisão real por conversão explícita, com a sintaxe (Double)valor proposta pelo autor.
- [x] Casts numéricos verificados, (String) escalar e identidade Boolean, inclusive em Const/Optional.
- [x] Precedência, promoção Byte/inteiro, promoção numérica já existente e regras de conversão/overflow documentadas.
- [x] Editor com Xor/Mod/casts; exemplo Operadores.spie; exemplos e testes anteriores migrados.

Verificação: 337 casos de operadores/casts, 190 de editor/formatação e todas as demais suites passaram. O teste integrado confere máscaras Byte, aliases ByRef, / e Mod negativos, divisão real, concatenação CP1252 no Watch e erros 13/11.

Literais hexadecimais/binários foram entregues em 6G. Casts numéricos estritos de String e Val para extração do primeiro número estão entregues; contrato em NUMERIC_TEXT.md.

Migração documentada no README: & deixou de ser AND inteiro, + deixou de concatenar strings e Integer deixou de ter limite de 32 bits. A sessão do usuário permanece preservada, sem reescrita automática.

## 5A. Entregue — funções globais BASIC de String

O autor limitou a entrega atual às funções BASIC, deixando a Voodoo para depois. Inventário da referência e contrato: [STRING_API.md](STRING_API.md).

- [x] Left/Right/Mid, com base 1 e sem alterar o argumento original.
- [x] Trim/LTrim/RTrim, Len/LenB, LCase/UCase e StrReverse.
- [x] Chr/Asc com ANSI CP1252 e conversão para String Code.
- [x] InStr/InStrRev, StrComp e Replace com parâmetros opcionais BASIC.
- [x] Space e String para repetição.
- [x] Constantes vb... de comparação e texto, somente leitura.
- [x] Serviços NLS do Windows por callbacks, preservando a independência do Core.
- [x] Integração de nomes/realce, ajuda, exemplo String_BASIC.spie e testes dedicados.

Verificação: 270 casos BASIC, 204 de editor/formatação e todas as demais suites passaram, incluindo o exemplo na IDE, NLS, Watch CP1252, pureza e erro 5. O Core isolado também compilou e passou em 266 verificações sem Qt/backend Windows. Os métodos Voodoo continuam fora desta entrega.

## 5B. Direção escolhida — funções BASIC e armazenamento ANSI/Unicode

- [x] O autor escolheu funções globais BASIC; propriedades/métodos com ponto após String foram removidos.
- [x] Leitura direta X(I), base 1, uma unidade ANSI/Unicode como String, bounds e Watch sem execução.
- [x] Escrita X(I) = "a", exatamente uma unidade, validação compile/runtime, comprimento preservado e COW/ByRef.
- [x] Casts numéricos estritos de String, inteiros exatos e Val para extrair o primeiro número, com vírgula/ponto e milhares validados. Contrato: NUMERIC_TEXT.md.
- [x] Somente Option String Code ANSI (8 bits) ou Unicode (16 bits UTF-16, padrão).
- [x] Cabeçalho DWORD de bytes, terminador externo ao comprimento e preservação de NUL interno.
- [x] DLL ByRef usa armazenamento original; padrão incompatível diagnosticado em compilação. Um novo NUL não muda o tamanho; o usuário trata o retorno.

Contrato: STRING_STORAGE.md. Casts numéricos de String e Val estão entregues. Formatação, novas funções globais de String e Join continuam assuntos para decisão posterior. Split e Regex estão entregues nas etapas seguintes. O inventário da referência foi preservado em STRING_VOODOO_REFERENCE.md, sem representar uma API aprovada pendente.

## 5C. Regex Voodoo — entregue

- [x] Objeto Regex com Text/IgnoreCase, Matches/Search/Reset e resultados Index/Length/Value/Success.
- [x] Dim/Static As New Regex, referências/ByVal/ByRef/retorno, fontes independentes e integração da IDE.
- [x] Dialeto único Voodoo, sem Mode ou motor de tokens separado; padrões preparados e busca sequencial.
- [x] ANSI/UTF-16 com NUL interno, snapshots/Watch, cancelamento/orçamento e exemplo Regex_Busca.spie.

Contrato: REGEX_API.md.

## 5D. Split e instâncias — entregue

- [x] Objeto padrão Split, Delimiter espaço e Compare binário por padrão.
- [x] Next/Reset e Value/Index/Length/Success, preservando campos vazios e separador completo.
- [x] Token(N) direto sem consumo nem alteração de resultado.
- [x] Dim/Static As New Split, referências/rotinas e fontes aninhadas independentes.
- [x] ANSI/Unicode, comparação NLS, ajuda e snapshots de propriedades. Contrato: SPLIT_API.md.

## 6. Entregue — tempo e bordas

- [x] Captura atômica do estado vivo e transições em primário congelado; secundário sincronizado inicialmente e copiado no fim do ciclo.
- [x] Pressed/Released e PressCount/ReleaseCount, sem consumir consultas nem perder toques completos entre capturas.
- [x] HeldTime/HeldDown por referência de tecla/botão, com timestamps e duração em segundos.
- [x] System.Elapsed/Interval/Cycle monotônicos, estáveis por ciclo e somente leitura.
- [x] Every por ponto de chamada, primeira consulta False, pulso estável e sem rajadas de períodos perdidos.
- [x] Filtro de sintéticos/repetição, drenagem independente do monitor e ressincronização de fontes SDL.
- [x] Pausa mínima real de 1 ms depois do trabalho em TODOS os modos, incluindo Ilimitado, com parada interruptível.
- [x] Realce/formatação, ajuda, Watch temporal e exemplo TempoBordas.spie.

Verificação: 100 casos temporais, 105 verificações de agendador nesta rodada, 216 de editor e todas as regressões passaram. Backend confirmou pulsos SDL entre capturas, ausência de consumo por snapshot de monitor, filtragem sintética e hotplug. IDE confirmou relógio/Every/Watch, diagnóstico de referência e piso no modo ilimitado. O número de amostras de agendador pode variar entre rodadas.

## 6B. Entregue — matemática e transformações sem histórico

- [x] PI/HALF_PI/TWO_PI/DEG_TO_RAD/RAD_TO_DEG/EULER como constantes Double somente leitura.
- [x] Sin/Cos/Tan, Asin/Acos/Atan/Atan2, Sqrt/Pow/Sq, Exp/Log/Log10, Radians/Degrees e Hypot.
- [x] Floor/Ceil/Round/Trunc; Round com metades para longe de zero, conforme pedido do autor.
- [x] Map com Optional Boolean limitar=True, faixas invertidas e extrapolação com False; nome Map solicitado pelo autor.
- [x] Lerp, Wrap, WrapAngle e AngleDelta, com convenções angulares documentadas.
- [x] Editor/realce, ajuda, exemplo Matematica.spie, suíte matemática e smoke integrado com Watch/diagnósticos.

Contrato completo: MATH_API.md. São funções puras, sem histórico, com argumentos/resultados finitos e erros 5/6/13.

Verificação: 301 casos matemáticos, 234 de editor/formatação e as 15 suítes de regressão passaram. O smoke da IDE carrega Matematica.spie, verifica os resultados no Watch, recuperação de domínio inválido e diagnósticos de overflow/tipo.

## 6C. Entregue — filtros com histórico, FPS no script e DeltaTimer

- [x] `FilterMode.Smooth` e `FilterMode.SmoothAngle` com fator por amostra.
- [x] Delta, MovingAverage, Median, RateLimit e RejectSpike.
- [x] Derivative/Integrate com intervalo em ms fornecido explicitamente pelo script.
- [x] `Filter` mantém histórico por instância, processa uma amostra por `Update` e expõe `Reset()` e propriedades no Watch.
- [x] System.FPS gravável (0..1000), inclusive 100, transacional e com prioridade da atribuição do script; combo define taxa inicial.
- [x] System.DeltaTimer em ms reais, congelado por snapshot e zero inicial.
- [x] Editor/ajuda, exemplo Filtros.spie, testes próprios e integração de Watch/diagnósticos/agendador.

Suavização acompanha o FPS configurado, sem adaptação automática por tempo. A preferência do autor é 100 FPS (período-alvo de 10 ms); DeltaTimer informa o intervalo real quando o script quiser compensá-lo. O piso de descanso de 1 ms continua valendo. Contrato: FILTERS_API.md.

Verificação: 172 casos próprios de filtros/FPS, 248 de editor/formatação, 146 verificações de agendador nesta rodada e as 16 suítes de regressão passaram. Smoke confirma o exemplo, taxa 100, ms no Watch, canais separados e diagnósticos 5/13. O número de amostras do teste de agendador pode variar.

Sleep bloqueante não faz parte do script cíclico. Static do usuário continua sendo estado da rotina. Fusão IMU/quaternions e filtros avançados seguem para discussão posterior.

## 6D. Entregue — larguras fixas, arrays contíguos e Type

- [x] Byte8 sem sinal; Short16, Integer32 e Long64 com sinal, casts e limites próprios.
- [x] Arrays numéricos físicos contíguos, sem marshalling de ida/volta para acesso nativo ByRef.
- [x] Type com Pack 1 por padrão, campos fixos/nested/arrays fixos e Pack 2/4/8 explícito.
- [x] Campos/elementos atribuíveis e ByRef, cópia ByVal, Static e retorno de Type.
- [x] SizeOf/OffsetOf, WriteBytes/ReadBytes, endian explícito e validação atômica do decode.
- [x] Prova com DLL separada de layout packed e mutação no buffer original.
- [x] Editor, Watch, ajuda e exemplo TiposBinarios.spie.

Verificação: 158 casos de layout/ABI, 175 de Const/arrays, 258 de editor/formatação e as 17 suítes completas passaram, incluindo exemplo/Watch e DLL de teste.

Contrato: BINARY_LAYOUT.md. Esta entrega substitui a antiga regra Integer=Long descrita no histórico da entrega 4. Declare/carregador de DLL foi entregue em 6E; protocolos de dispositivos usam essa base nas integrações futuras.

## 6E. Entregue — Declare Function/Sub e DLLs

- [x] Declare na aba de rotinas, Lib/Alias, Ansi padrão/Unicode explícito e continuação `_`.
- [x] Parâmetros/retornos escalares na ABI Win64 e bits assinados de DWORD/ponteiros.
- [x] Buffers String preparados, independentes por parâmetro, cópia ByRef ordenada e retorno de ponteiro materializado imediatamente.
- [x] Any apenas ByRef; arrays fixos/Type no endereço original.
- [x] Err.LastDllError, conversores de ponteiro, erros do loader e resolução preguiçosa.
- [x] Fase nativa excluída do orçamento; pausa real de 1 ms preservada após todo o trabalho.
- [x] Editor, ajuda, exemplo Declare_DLL.spie e testes com DLL separada/Win32.

Contrato: DECLARE_API.md. O backend atual é Windows x64; callbacks BASIC, varargs e agregados nativos por valor são evoluções posteriores.

Verificação: 67 casos próprios de Declare/DLL, 270 de editor/formatação, 159 de agendador nesta rodada e 18 suítes completas passaram. DLL própria confirma ABI/retornos/buffers/cópia ordenada; smoke usa Win32 real e Watch/diagnósticos.

## 6F. Entregue — ordenação numérica nativa

- [x] HeapSort e ShellSort C++ crescentes para Byte/Short/Integer/Long/Float/Double.
- [x] Inicio/final opcionais e inclusivos, validados por LBound/UBound antes da mutação.
- [x] Armazenamento tipado original, ByRef/ByVal e campos numéricos packed sem marshaling do array.
- [x] Execução sem polling interno, com tempo nativo excluído do prazo BASIC como DLL, conforme decisão do autor.
- [x] Assinaturas/realce/ajuda, exemplo Ordenacao.spie e suíte própria. Contrato: SORTING_API.md.

## 6G. Entregue — bases numéricas e agrupamento visual

- [x] Literais 0x/0b como Long64, inclusive padrões de bits com sinal e precisão acima de 2^53.
- [x] IDE completa hex para 2/4/8/16 dígitos e binário para 8/16/32/64, sem remover zeros.
- [x] Formatação automática, Undo/cursor, snippets, realce, ajuda e exemplos; contrato INTEGER_LITERALS.md.

## 7A. Entregue — atalhos, navegação e depuração

- [x] Shift+F2 com escopos e campos de Type; a revisão de 02/12 removeu os combos da aba.
- [x] Ctrl+T para grafia/espaçamento/indentação estrutural, preservando comentários e Undo.
- [x] Ctrl+F/F3 e Shift+F3, com busca circular e opção de case.
- [x] F5 Executar/Pausar/Continuar, F12 Parar, F8 passo para dentro e F9 breakpoints. O contrato atual substitui o antigo F6: EXECUTION_KEYS.md.
- [x] Bootstrap de um ciclo antes da primeira parada, declaração fora do passo e botão 1 ciclo.
- [x] Pausa mantém último ciclo publicado; captura congelada e inspeção de locais/arrays.
- [x] Breakpoints na margem, atualização dinâmica e persistência opcional.
- [x] Orçamento exclui pausa; piso real de 1 ms permanece após o trabalho.

Contrato: IDE_DEBUG.md. Exemplo: Depuracao.spie.

Verificação: 42 casos de debugger Core, 23 de Engine/debugger, 291 de editor/formatação e 20 suítes completas passaram. Smoke verifica atalhos/pausas/locais/navegação/busca/persistência; Core isolado também passou. Na DELL, F9 tem conflito externo com o atalho global de webcam do LegacyBridge; a margem e a ação da IDE estão verificadas.

## 7B. Entregue — layout e acabamento visual

- [x] Painel inferior compacto restrito ao código, abas Log/Erros/Debug independentes e laterais até a base.
- [x] FPS 30/60/90/120/Máximo, listas sob o campo e persistência compatível.
- [x] Abrir/Salvar na barra, hover dos comandos/controles da janela e X legível na busca.
- [x] Watch com colunas limitadas ao viewport, reticências à esquerda e tooltip completo.

## 7C. Produtividade da IDE — entregue e próximas evoluções

- [x] Sugestões contextuais após ponto, As e =, com escopos, tipos/campos/arrays e predefinidos.
- [x] Assinaturas com opcionais/ByVal/ByRef por hover de 1 s; documentação por clique na Ajuda Contextual.
- [x] Valores em ajuda/tooltip somente durante pausa, sem executar funções ou DLLs.
- [x] F5 dinâmico Executar/Pausar/Continuar, Passo F8 separado e Parar F12, com comandos locais no release e proteção contra autorrepetição.
- [ ] Inventariar e cobrir as lacunas restantes do Watch. Arrays (inclusive dinâmicos), campos de Type e estado de Regex/Split já têm cobertura documentada.
- [x] Navegação para declarações com Shift+F2.
- [x] Colunas UTF-8 convertidas para UTF-16/grafemas na IDE, com aba/linha/coluna/código na tabela de erros.
- [x] Snippets atuais com campos selecionáveis, Tab/Shift+Tab, nomes ligados e indentação contextual.
- [x] Formato .spie versão 1 consolidado, validação antes de aplicar, metadados adicionais preservados e configurações portáteis documentadas.
- [x] Persistir tamanho/posição normal e estado maximizado da janela, independente do projeto.
- [x] Aba Desempenho com custos por etapa, média/máximo/P95, folga de FPS, pausa/espera e fase de falha.

Passos/breakpoints básicos foram entregues em 7A. Evoluções avançadas do depurador seguem para discussão posterior.

Avanço por chamadas entregue: Shift+F8 passa por cima e Ctrl+F8 termina a rotina, com release protegido, profundidade/recursão e respeito aos breakpoints. O autor limitou a rodada a esses dois comandos; contrato em DEBUG_DEPTH_STEPS.md.

## 8. Refinamentos de tipos e dispositivos Windows

- [x] Date especial de Double de 64 bits, calendário Gregoriano estrito, aritmética e ABI OLE/VB6.
- [x] Currency com quatro casas fixas, int64 escalado, aritmética decimal verificada, Format/Any e ABI CY. Contrato: CURRENCY_API.md.
- [x] DateTime com ordem obrigatória vbDayFirst/vbMonthFirst/vbYearFirst, DateSerial/TimeSerial/Now e componentes. Contrato: DATE_API.md.
- [x] Format numérico/de datas, parâmetros BASIC Any e VarType/TypeName para despacho externo por Select Case. Contrato: FORMAT_ANY.md.
- [x] Mesmo caminho de coleção SDL/Windows retoma o slot durante a sessão; IDs SDL temporários não criam slots novos na reconexão. Persistência entre sessões e troca de caminho continuam posteriores.
- [ ] Nomes canônicos e mapeamento de eixos/botões entre fabricantes.
- [x] Validação física com quatro coleções HID: botões, eixos, POV, contadores, saída sintética, desconexão e reconexão. Evidências em HARDWARE_TESTS.md.
- [x] Regressão automatizada com dois controles virtuais SDL de mesmo nome: slots, eixos, bordas e saídas independentes; desconectar um preserva o estado do outro. As duas teclas simuladas não voltam como entrada. Ver `windows_backend` em HARDWARE_TESTS.md.
- [ ] Ampliar bancada com dois controles físicos independentes de fabricantes diferentes e entrada física simultânea à saída sintética.

## 9. Comunicação e hardware — serial genérica inicial

- [x] Enumerar portas COM presentes, nome, descrição e identidade PnP.
- [x] OpenSerial/CloseSerial, baud/bits/paridade/stop bits/fluxo e DTR/RTS explícitos.
- [x] ReadSerial/WriteSerial binários não bloqueantes, filas limitadas em segundo plano e contagens parciais.
- [x] Estado/erro assíncrono, fechamento ao parar/falhar e testes com serviço injetado e Windows.
- [x] Ajuda, exemplos e contrato SERIAL_API.md. Arduino/display são somente bancada externa.
- [x] Enumeração HID na linguagem com ListHID, filtros VID/PID opcionais e metadados/caminhos por coleção. Contrato: HID_API.md.
- [x] OpenHID/CloseHID por caminho, tamanhos de descritor, buffers/filas nativas e ReadHID/WriteHID de relatórios inteiros. Contrato: HID_IO_API.md.
- [x] GetHIDFeature/SetHIDFeature síncronos na linguagem, Report IDs, buffers Byte/offset, acessos e exemplo com restauração; contrato HID_IO_API.md.
- [x] Serial binária física e quatro coleções de controles validadas; Raw HID/feature verificados externamente por Win32.
- [x] Reconexão da mesma coleção preserva JoystickN na sessão.
- [ ] Protocolo futuro de emulação de hardware, sem CDC e gravado por gravador.

## 10. Entregue — interface de usuário (`Gui`) e diálogos (`Dialog`)

Entregue e verificado (03/12/2026):

- [x] Bloco `With ... End With` e função `RGB(R, G, B [, A = 255])` com formato `0xAARRGGBB`.
- [x] `Gui` v1: janelas Win32 leves, árvore plana (`Gui.Create.<Tipo>(Chave)` / `Gui.<Tipo>(Chave)`), chaves case-insensitive/inteiras, 7 controles tipados (`Label` transparente por padrão, `Button`, `CheckBox`, `TextBox`, `ProgressBar`, `Slider`, `Canvas` com double buffer sem flicker), `GuiAlign` e snapshot de eventos por ciclo.
- [x] `Dialog`: singleton independente de `Gui`, modo bloqueante cooperativo (cancelável por Parar/F12) e modo assíncrono (`Start*`/`Done`), `Message`, `OpenFile`, `SaveFile`, `Color` e `InputBox` estilo VB6 com `SetItems`/`AddItem`, combo/lista/autocompletar, máscaras (`Text`/`RawText`) e validação em tempo real (`Date`/`Number`, atalhos `DATA;`/`NUM;`).
- [x] `Gui` v2: novos controles (`Frame` visual estilo VB6 sem agrupamento estrutural, `ComboBox`, `ListBox` com `AddItem`/`SetItems`/`RemoveItem`/`Clear`/`Item`/`Count`/`SelectedIndex`/`SelectedText`/`Changed`, `Radio` com `Group` opcional e exclusividade mútua automática).
- [x] `Canvas` avançado: eventos de mouse snapshotted por ciclo (`MouseX`, `MouseY`, `MouseOver`, `MouseDown`, `MouseClicked`, `MouseRightClicked`) e `DrawImage(X, Y, Arquivo [, Largura, Altura])` com alpha blending e cache em memória para PNG/BMP.
- [x] Ergonomia da `Gui`: `Gui.Center()`, `Gui.Anchor(GuiAnchor.* [, MargemX, MargemY, TelaCheia])` para os 9 quadrantes da tela, `.Tooltip`, `.Focus()`, `.Focused`, `.Hover`, e extras no `TextBox` (`.Password`, `.ReadOnly`, `.MultiLine`, `.AppendLine`, `.Clear`).

## 11. Entregue — resolução hierárquica de projeto (`#Include` e `#Library`)

Entregue e verificado (03/12/2026):

- [x] **`#Include` (`.spi`)** com busca em ordem de precedência:
  1. `./<arquivo>.spi` — pasta do projeto `.spie`
  2. `./Include/<arquivo>.spi` — pasta `Include` local do projeto
  3. `<ExeDir>/Include/<arquivo>.spi` — pasta `Include` global do executável
- [x] **`#Library` (`.spx`)** seguindo a mesma regra hierárquica:
  1. `./<arquivo>.spx` — pasta do projeto `.spie`
  2. `./Library/<arquivo>.spx` — pasta `Library` local do projeto
  3. `<ExeDir>/Library/<arquivo>.spx` — pasta `Library` global do executável
- [x] **DLL / binário referenciado pelo `.spx` (`Binary "..."`)** com busca em ordem de precedência:
  1. `./<arquivo>.dll` — pasta do projeto `.spie`
  2. `./Library/<arquivo>.dll` — pasta `Library` local do projeto
  3. `<ExeDir>/Library/<arquivo>.dll` — pasta `Library` global do executável
  4. Locais padrão do sistema (`PATH` / `System32` / busca padrão do loader do Windows)
- [x] **Projeto ainda não salvo:** pula as etapas locais e resolve apenas no diretório global do executável (e sistema, para DLLs).
- [x] **Escopo de diretivas:** `#Include` e `#Library` permanecem exclusivos da aba Inicialização, sem aninhamento entre arquivos `.spi`.
- [x] **Precedência (shadowing):** arquivo local sempre vence o global; diagnósticos e tooltips da IDE identificam claramente a origem resolvida (`[Projeto]`, `[Projeto/Include]`, `[Projeto/Library]`, `[Global]` ou `[Sistema]`).
- [x] **Autocompletar na IDE:** sugestões de `#Include` e `#Library` listando arquivos locais do projeto e globais com indicação de origem.
- [x] **Suporte a `String` e `Property Get`/`Property Let` no `SPX/1`:** cabeçalho explícito `StringCode ANSI|Unicode|UTF8`, empréstimo direto zero-copy em `ByRef` quando coincide com `Option String Code`, conversão estrita sem perda silenciosa (erro 1005) em `ByVal`/retorno e propriedades nativas em `Object`.

## 12. Assistente / Designer Visual de Formulários (`.spi`) — futuro

Etapa futura condicionada à conclusão da `Gui` (10) e da resolução hierárquica de `.spi` por projeto (11):

- [ ] Gerar e reler formulários como `.spi` comum em ScriptPIE (sem formato binário fechado), com cabeçalho de metadados e bloco demarcado de layout (*round-trip* preservando o código do usuário).
- [ ] Expor controles do formulário como campos tipados (`GuiLabel`, `GuiButton`, `GuiCanvas`, etc.) em `Class`/`Module`, habilitando autocompletar estilo VB6 no script principal.
- [ ] Janela auxiliar de edição visual na IDE (paleta de controles da `Gui`, grade com snap, redimensionamento e inspetor de propriedades), salvando o `.spi` diretamente na pasta do projeto.

## Etapas posteriores

- Emulação e saídas de teclado/mouse/gamepad por hardware externo; a leitura/escrita Raw HID pelo ScriptPIE já está entregue na etapa 9.
- GPIO/ADC/PWM via microcontrolador.
- Extensões de serial e integrações avançadas; serial COM genérica inicial está entregue na etapa 9 e Declare básico em 6E.
- Integrações de dispositivos e fusão em DLL sobre a base binária (6D) e Declare (6E); HeapSort/ShellSort básicos já foram entregues como intrínsecos C++.
- Raspberry Pi 3/4/5, GPIO local e backends Linux.
- Outros sistemas e integrações avançadas.

A arquitetura deve preservar esses caminhos, mantendo Core/contratos independentes da plataforma.

## Definição de pronto para cada recurso

1. Fechar as regras necessárias e registrar decisões.
2. Implementar análise, validação e execução.
3. Respeitar cancelamento, orçamento e descarte de saídas parciais.
4. Integrar formatação, realce, ajuda e snippet quando aplicável.
5. Verificar casos normais, aninhamento, limites e erros com testes relevantes.
6. Documentar e fornecer exemplo executável.
7. Atualizar a distribuição portátil preservando a sessão do usuário.

## `VirtualJoy` — árvore de desenvolvimento

1. Instância padrão (auto-attach preguiçoso no ID 1) e `As New VirtualJoy`: inventário, `Attach(Id)` / `Detach()` / `Attached` unificados com `Joystick`, e publicação de eixos, botões e POV após o ciclo. Dispositivos vJoy (`1234:BEAD`) são filtrados da enumeração SDL3 no backend (como o Wii Remote), evitando realimentação e mantendo `Joystick` livre para controles físicos.
2. Snapshot `VirtualJoy.FFB` antes do ciclo: estado do dispositivo, coleção por ID de efeito e estimativa de força constante com `ForceValid`.
3. Verificação na DELL: vJoy 2.1.9, vínculo, publicação, neutralização, liberação e efeito constante enviado por DirectInput. Ver [API e exemplo](JOYSTICK_OUTPUT_DESIGN.md).
4. **Saída FFB física (`Joystick.HasFFB` e `Joystick.FFB`, Fase 1):** modelo compartilhado em `Core/Ffb`, pareamento SDL3 ↔ DirectInput por caminho HID, força direta persistente (`ForceX`/`ForceY`/`SetForce`/`SetForcePolar`), controle manual por `Effect(Id)` (`1..255`, Constant/Ramp/Periodic/Condition/Envelope), checagem de suporte (`Supports`, `AxisCount`), tolerância silenciosa, pausa automática no depurador e liberação no F12. Ver [FFB_DESIGN.md](FFB_DESIGN.md) e `examples/Joystick_FFB.spie`.
5. **Modelo unificado `Joystick` + `VirtualJoy`:** remoção completa de `Joystick1..N` e de `Acquire`/`Release`/`Acquired` no `VirtualJoy`. `Joystick` padrão nasce em `Attach(1)` (acompanhando dinamicamente o 1º controle físico conectado); instâncias adicionais via `As New Joystick` usam `Attach(Index)`, `AttachById(VID, PID [, Occurrence])`, `AttachByPath(Path)` e `Detach()`. Ver [JOYSTICK_IDENTITY.md](JOYSTICK_IDENTITY.md).
6. **Objeto `XInput` físico (`xinput1_4.dll` / `xinput1_3.dll`):** slots `1..4` no mesmo modelo `Attach`/`Detach`/`Attached` + instância padrão em `Attach(1)` + `As New XInput`, analógicos com Y padronizado (`-1` cima / `+1` baixo), gatilhos independentes, 15 botões com funções temporais, vibração persistente (`LeftMotor`/`RightMotor`, limitada automaticamente a `0..1`, pausa no depurador e rollback transacional) e metadados/bateria, convivendo sem filtro com `Joystick`. Ver [XINPUT_API.md](XINPUT_API.md) e `examples/XInput.spie`.

As entregas 1 a 6 acima estão incluídas na distribuição datada de 06/12/2026.

**Outras frentes:** pass-through direto (`VirtualJoy.FFB` → `Joystick.FFB`, Fase 2), mapeamento canônico de joystick físico, lacunas gerais do Watch e Designer Visual de Formulários `.spi` (etapa 12).

**FFB — Fase 2 (pass-through):** adicionar encaminhamento direto (`Mirror` / `CopyFrom` de `VirtualJoy.FFB` para `Joystick.FFB`) sobre o mesmo modelo `Core/Ffb` e reconciliador DirectInput da Fase 1.

**Decisões abertas:** arrays multidimensionais e novas funções globais de String como `Join`. `Exit Select` foi adiado: um `Case` já termina sem executar o seguinte. Regex Voodoo já está entregue; os demais métodos da referência Voodoo não constituem uma API aprovada.

**Futuro:** identidade de slots entre sessões, emulação de hardware, GPIO/ADC/PWM, fusão de sensores, callbacks/varargs/agregados nativos por valor e backends Linux/Raspberry Pi.

Múltiplos Loops em threads independentes ficam para discussão posterior.
