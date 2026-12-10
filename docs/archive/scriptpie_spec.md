# ScriptPIE — Especificação funcional e técnica (histórica)

> Documento histórico da concepção inicial. Não representa o contrato atual da linguagem.

> **Versão:** 0.1 — documento inicial para implementação  
> **Estado:** decisões consolidadas a partir das conversas; os itens marcados **[PROPOSTA]** ou **[EM ABERTO]** não são decisões fechadas.  
> **Nome:** ScriptPIE é um nome de trabalho.  
> **Referência visual:** `scriptpie_ide_mockup.png` (mockup ilustrativo, não é captura de um aplicativo funcional).

*O mockup original não acompanha este repositório.*

## 1. Visão do produto

Criar uma ferramenta **leve de automação e mapeamento de entradas para Windows**, inspirada no **GlovePIE**, no **JoyToKey** e na facilidade de automação do **AutoIt**.

O diferencial não é oferecer apenas uma tela de configuração de botões: é possibilitar ao usuário **escrever scripts curtos e expressivos** que leiam teclado, mouse e controles conectados ao computador, processem esses estados e produzam eventos virtuais de teclado e mouse.

Exemplo de experiência desejada:

```vb
Keyboard.Space = Joystick1.Button1
Mouse.X = Joystick1.X * 5
Mouse.Y = Joystick1.Y * 5
```

O usuário escreve algumas linhas, pressiona **Executar** e as relações passam a ser avaliadas continuamente.

### Princípios do projeto

1. **Simples para quem escreve scripts:** sem `{}`, sem `;` obrigatório, sem indentação obrigatória e sem `begin` para cada bloco.
2. **Ciclo previsível:** ler entradas, executar um script inteiro, consolidar saídas, publicar saídas, aguardar próximo ciclo.
3. **Nenhuma operação bloqueante dentro do script cíclico.**
4. **Objetos quando ajudam, não por obrigação:** funções simples continuam globais, como `Abs(x)`; dispositivos aparecem como `Joystick1.X`.
5. **Sem drivers especiais no MVP:** entrada por APIs existentes do Windows e saída por emulação de teclado/mouse em software.
6. **Começar pequeno:** interpretar o básico e demonstrar um mapeamento real antes de implementar todo o restante da linguagem.
7. **Separação da plataforma:** permitir substituir futuramente os backends de entrada/saída sem reescrever o parser ou o runtime.

---

## 2. Escopo e não objetivos

### 2.1 MVP — primeira versão utilizável

**Entradas:**
- Estado do teclado físico.
- Estado do mouse físico: botões e movimento, quando disponível.
- Joysticks e gamepads identificados pelo Windows; expor botões e eixos com nomes estáveis no script.
- Detecção de conexão/desconexão e apresentação dos dispositivos na interface.

**Saídas:**
- Simular pressionamento e soltura de teclas.
- Simular botões do mouse, movimento e rolagem.
- Sem exigir um dispositivo virtual de gamepad no MVP.

**Ambiente:**
- Editor de scripts com duas abas lógicas.
- Executar, Parar, seletor de velocidade e estado da execução.
- Árvore de dispositivos e monitor de valores.
- Snippets de estruturas de controle na lateral direita.
- Exibição de erros com linha e mensagem.

**Interpretador:**
- Analisar/compilar o texto para uma representação interna **uma vez** ao iniciar a execução (AST é suficiente).
- Executar a representação interna a cada ciclo; não fazer parsing do texto a cada passagem.
- Variáveis, expressões, tipos básicos, condicionais e laços.
- Evoluir progressivamente para funções/procedimentos, `GoTo` e tratamento de erros.

### 2.2 Fora do MVP, mas preservado como direção

- Placa **Arduino Pro Micro / ATmega32U4**, firmware Raw HID sem CDC, teclado/mouse/gamepads HID físicos e GPIO/ADC/PWM.
- Consoles/controladores específicos (Wii Remote, DualShock 3/SIXAXIS) que possam exigir módulos e protocolos próprios.
- Emulação de joystick virtual por driver no Windows; **não** introduzir essa exigência na primeira entrega.
- Linux, Raspberry Pi e Android.
- MIDI, OSC, voz, reconhecimento de gestos, JIT, extensões de terceiros e depuração avançada.
- Classes definidas pelo usuário, herança e arquitetura OO complexa.

---

## 3. Stack tecnológica sugerida — não é requisito irrevogável

| Camada | Escolha sugerida | Observações |
|---|---|---|
| Linguagem do aplicativo | **C#** | Bom equilíbrio entre implementação e manutenção. |
| Runtime | **.NET 10** | Verificar suporte no ambiente de desenvolvimento. |
| GUI | **Avalonia UI** | Perspectiva de portabilidade futura. |
| Editor | **AvaloniaEdit** | Syntax highlighting, números de linha, cursor, seleção. |
| Teclado/mouse de entrada | **Windows Raw Input** | Capturar estados e identificar dispositivos onde possível. |
| Joysticks/gamepads | **SDL3** | Camada de dispositivos, com fallback/adaptadores quando necessário. |
| Emulação de teclado/mouse | **Windows SendInput** | Backend de software; sujeito às limitações de segurança do Windows. |
| Execução dos scripts | **AST interpretada** | Sem JIT inicialmente; parser executado apenas ao carregar/alterar script. |

**Importante:** a escolha da stack acima foi uma recomendação discutida, não uma exigência explícita do autor. O agente pode justificar ajustes, mas deve preservar a separação entre **Core**, **Devices** e **IDE**.

### Estrutura lógica

```text
ScriptPIE
├─ Core
│  ├─ Lexer / Parser
│  ├─ AST e validação semântica
│  ├─ Sistema de tipos e símbolos
│  ├─ Interpretador / Runtime
│  └─ Agendador cíclico e diagnósticos
├─ Devices
│  ├─ Modelo uniforme de entradas
│  ├─ Estado desejado de saídas
│  └─ Interfaces de backends
├─ Platform.Windows
│  ├─ Leitura de teclado e mouse
│  ├─ Leitura de gamepads
│  └─ Emulação de teclado e mouse
└─ IDE
   ├─ Editor (2 abas)
   ├─ Árvore de dispositivos / monitor
   ├─ Biblioteca de snippets / ajuda
   └─ Console e erros
```

---

## 4. Ciclo principal de execução

A aba **Loop Principal** contém instruções executadas repetidamente, sem exigir um `while true` ou `loop` envolvendo o texto.

### Passos de um ciclo

1. **Entrada:** criar um snapshot consistente dos estados do teclado, mouse e gamepads.
2. **Execução:** avaliar o script do início ao fim usando esse snapshot.
3. **Saída:** consolidar o estado de teclado/mouse que o script deseja publicar.
4. **Publicação:** enviar eventos de entrada necessários (preferencialmente somente mudanças).
5. **Sincronização:** aguardar o próximo prazo, se a execução não estiver no modo ilimitado.

```text
Ao pressionar Executar:
    analisar texto e construir AST
    validar referências e estruturas
    inicializar variáveis persistentes
    iniciar runtime

Enquanto executando:
    entrada = CapturarSnapshot()
    saidaPendente = PrepararSaidas()
    ExecutarAST(entrada, saidaPendente)
    PublicarSaidas(saidaPendente)
    AguardarProximoPrazo()
```

### 4.1 Frequência

Menu com:
- **30 FPS** (aprox. 33,33 ms por ciclo)
- **60 FPS** (aprox. 16,67 ms)
- **120 FPS** (aprox. 8,33 ms)
- **Ilimitado**

**[PROPOSTA]** Padrão: 60 FPS. O intervalo configura a distância desejada entre **inícios de ciclos** e não uma espera extra que se soma ao tempo do script. Usar relógio monotônico e não acumular atrasos indefinidamente.

### 4.2 Sem comandos bloqueantes

Não permitir `Sleep()` bloqueante dentro do script principal. O motor inteiro deve permanecer responsivo e poder ser interrompido pelo botão **Parar**.

**[PROPOSTA]** Expor propriedades como:

```vb
System.FPS = 120
// ou
System.Interval = 8.333
```

Mudanças de frequência seriam aplicadas ao agendamento de ciclos seguintes. Temporizadores futuros devem ser **não bloqueantes** (`Pressed`, `HeldDown`, `Every`, timers), sem suspender toda a execução.

### 4.3 Entradas rápidas

Um clique que começa e termina entre dois ciclos pode desaparecer se apenas estados instantâneos forem lidos. **[PROPOSTA]** O coletor de entrada deve manter transições/counters além do estado atual para funções como `Pressed()` e `Released()`.

### 4.4 Saídas e segurança

- O script atualiza um **estado desejado**; não chama `SendInput` a cada atribuição.
- Publicar apenas as mudanças relevantes, evitando injetar a mesma tecla a cada FPS.
- Ao clicar **Parar**, liberar teclas/botões que o ScriptPIE manteve virtualmente pressionados.
- Se houver erro não tratado no ciclo, **não publicar o resultado parcial** daquele ciclo, interromper o script e aplicar um estado seguro.
- Colocar limite de instruções/tempo por ciclo para evitar laços infinitos (`while`, `goto`, `do`); excedê-lo deve encerrar a execução com diagnóstico.

**[EM ABERTO]** Política para duas atribuições ao mesmo destino no mesmo ciclo (última atribuição vence, OR implícito ou erro); semântica exata de movimento relativo/absoluto do mouse; normalização dos eixos de joystick.

---

## 5. Organização da IDE

### 5.1 Duas abas de código

**Aba 1: Loop Principal**
- É o ponto de entrada repetido automaticamente a cada ciclo.
- Pode conter variáveis, atribuições, condicionais, laços, chamadas de funções/procedimentos, rótulos e tratamento de erro.
- **Não aceita declarações `Sub` ou `Function`.**

**Aba 2: Funções e Procedimentos**
- Contém declarações de `Function` e `Sub`.
- Funções/procedimentos executam somente quando chamadas.
- **Não aceita instruções soltas fora dessas declarações.**

As abas são divisões lógicas de um mesmo script/projeto, portanto seus símbolos podem ser resolvidos conjuntamente.

### 5.2 Layout visual

- **Topo:** nome do app, Executar, Parar, FPS, indicador `Executando / Parado / Erro`.
- **Esquerda:** árvore de `Keyboard`, `Mouse`, `Joystick1...N`; estado de botões e eixos; painel Watch.
- **Centro:** editor grande com realce de sintaxe, numeração de linhas e duas abas.
- **Direita:** biblioteca de **Blocos de Código (Snippets)** e ajuda contextual.
- **Parte inferior:** Saída/Log, Erros, Depuração; tempo de ciclo, FPS e posição do cursor.

O mockup anexo é **guia de visual**, não obrigação de reproduzir pixel a pixel.

### 5.3 Snippets inseridos no editor

Ao clicar em um item, inserir um **bloco completo na posição do cursor**. Se houver texto selecionado, futuramente permitir envolvê-lo com o bloco. Não confundir snippet com comando especial do interpretador: o painel insere texto válido.

Itens inicialmente desejados:
- `IF / THEN / ENDIF`
- `FOR / NEXT`
- `SELECT CASE / END SELECT`
- `DO / LOOP`
- `WHILE / WEND`
- `FUNCTION / END FUNCTION`
- `SUB / END SUB`
- `ON ERROR GOTO`

**Exemplo ao clicar em FOR:**

```vb
dim i as long
for i = 0 to x
    // Repete x+1 vezes

next i
```

Melhorias desejáveis: selecionar `x` após inserir, avançar com Tab entre campos, não duplicar `dim i` se já declarado e não colocar `Function`/`Sub` na aba de Loop Principal.

### 5.4 Ajuda e autocompletar

- Ao selecionar snippet ou comando: mostrar descrição curta, sintaxe e exemplo.
- Ao digitar `Joystick1.`: sugerir propriedades conhecidas, como `Button1`, `X`, `Y`, etc.
- Quando possível, mostrar **valor vivo** ao lado da propriedade.
- `Ctrl+/` para comentar/descomentar linhas com `//`; atalho próprio para `/* ... */`.

### 5.5 Erros na IDE

- Erro de análise ou execução: destacar **a linha exata**, com mensagem visível.
- Clicar no item da lista de erros leva o cursor ao ponto relevante.
- Exibir `Err.Number`, `Err.Description` e `Err.Line` quando aplicável.
- Um erro **não tratado** muda o estado de execução para **Erro/Parado** imediatamente; não tentar novamente no próximo ciclo.

---

## 6. Filosofia e sintaxe da linguagem

A linguagem é **inspirada no GlovePIE e BASIC/VB6**, sem meta de compatibilidade de 100% com scripts antigos.

### Regras de estilo aprovadas

- Não exigir `;` no fim de linhas.
- Não usar chaves `{}` para delimitar blocos.
- Indentação opcional; apenas visual.
- Não exigir `begin` após `if`, `for` ou outros blocos.
- Preferir atribuições curtas e nomes legíveis.
- Suportar chamada de funções globais (`Abs`, `Max`, etc.) e propriedades de objetos nativos (`Keyboard.Space`, `Joystick1.X`).
- **[PROPOSTA]** Palavras-chave insensíveis a maiúsculas/minúsculas (`if` = `IF`).
- Uma instrução por linha, exceto condicional curta `if ... then ...`; multiline por blocos explícitos.

### 6.1 Comentários — decisão fechada

| Forma | Regra |
|---|---|
| `//` | Ignora até o fim da linha |
| `/* ... */` | Ignora tudo até o fechamento |
| `/*` sem fechamento | Ignora até o fim do arquivo |

**Não usar** `'` nem `;` como comentários. Comentários não podem começar dentro de strings.

```vb
// Comentário curto
/* Comentário
   em várias linhas */

Keyboard.Space = Joystick1.Button1
```

**[PROPOSTA]** Avisar discretamente no editor quando houver `/*` sem `*/`, mesmo que seja válido pela especificação.

### 6.2 Literal de caractere — decisão fechada

Aspas simples significam **caractere numérico**, não comentário:

```vb
dim i as long
i = 'A'      // 65
i = 'a'      // 97
i = '0'      // 48
```

**[PROPOSTA]** Um caractere corresponde a um code point Unicode; escapes como `'\n'` e `'\x41'` podem ser aceitos. A tecla A e o caractere `'A'` são conceitos diferentes: teclado virtual deve ser exposto via `Keyboard.A` ou equivalente.

### 6.3 Strings

```vb
dim nome as string = "GlovePIE"
nome = nome + " Reloaded"
```

`String` deve ser **uma classe internamente**, porém não exigir `new` nem construtores explícitos para uso normal. Propriedades como `nome.Length` e métodos como `nome.ToUpper()` são desejáveis; `Len(nome)` também é uma possível conveniência futura. **[PROPOSTA]** Strings imutáveis internamente.

---

## 7. Tipos básicos — decisão fechada

| Nome no script | Representação interna |
|---|---|
| `Byte` | inteiro sem sinal de 8 bits (`uint8_t`) |
| `Integer` | inteiro com sinal de 32 bits (`int32_t`) |
| `Long` | inteiro com sinal de 64 bits (`int64_t`) |
| `Float` | IEEE-754 de 32 bits |
| `Double` | IEEE-754 de 64 bits |
| `Boolean` | booleano (`true`/`false`) |
| `Date` | data e hora no formato numérico do VB6/OLE Automation, armazenada em `double` |
| `String` | objeto/classe Unicode |

### 7.1 Date

- Seguir a convenção VB6/OLE: **30/12/1899 00:00 = 0.0**.
- Parte inteira: dias; parte fracionária: fração do dia.
- Ex.: `2.5` representa `01/01/1900 12:00`.
- Manter **tipo semântico Date** distinto de `Double`, embora ambos usem 64 bits.
- Para intervalos do motor, usar relógio **monotônico**, não relógio de calendário.

**[PROPOSTA]** Expor `Now()` e um literal de data como `#2026-11-09#`. Ainda não é necessária uma biblioteca completa de datas no MVP.

### 7.2 Valores iniciais e conversões

**[PROPOSTA]** Valores iniciais: números = 0, Boolean = false, String = `""`. Verificação de limites para `Byte` e acesso a arrays. `Long` significa 64 bits independentemente da plataforma.

**[EM ABERTO]** Regras exatas de promoção e conversão numérica, overflow, arredondamento, concatenação e divisão (`/` versus `div`). Defini-las em testes antes de depender delas.

---

## 8. Declarações e escopo

### 8.1 DIM

```vb
dim x as long
dim valor as double
dim nome as string = "ScriptPIE"
```

`Dim` no **Loop Principal** inicializa uma vez quando o script começa e a variável **mantém seu valor entre ciclos**. O runtime não deve recriar o array ou zerar suas variáveis a cada passagem.

### 8.2 STATIC

O uso de `Static` é desejado para variáveis locais de `Sub` e `Function` que permanecem entre chamadas, inspirado no VB6.

```vb
Function Contador() As Long
    Static n As Long
    n = n + 1
    Return n
End Function
```

**[PROPOSTA]** Variáveis `Dim` locais a funções reinicializam em cada chamada; `Static` persiste enquanto durar a execução do script.

### 8.3 CONST

```vb
const BUFFER_SIZE = 16
const DEADZONE = 0.1
```

Permitir constantes legíveis e utilizáveis em expressões e, futuramente, limites de arrays.

### 8.4 Arrays

Sintaxe de índices explícitos:

```vb
dim x(0 to 15) as long
dim i as long

x(i) = 100
i = (i + 1) & 15
```

- Arrays são tipados.
- Acesso fora de limites é erro de execução identificável.
- Persistem entre ciclos quando declarados no loop principal.
- `for` pode percorrer posições.
- **[PROPOSTA]** `Length`, `LowerBound` e `UpperBound` como propriedades futuras.

---

## 9. Expressões, operadores e comandos

### 9.1 Expressões e operações

Necessário desde cedo:

- Literais numéricos, booleanos, strings e caracteres.
- Atribuição `=`.
- Aritmética `+ - * /` e parênteses.
- Comparações `=`, `==`, `<>`, `<`, `<=`, `>`, `>=` **[EM ABERTO: fechar gramática exata para igualdade versus atribuição]**.
- Operadores lógicos (`and`, `or`, `not`) e bit a bit (`&`, etc.).
- Acesso a propriedades `Objeto.Propriedade` e a elementos `array(indice)`.
- Chamada de funções `Funcao(arg1, arg2)`.

Para o usuário, `Keyboard.Space` é uma **propriedade de um objeto nativo**; não é obrigatório instanciar `Keyboard`.

### 9.2 IF / THEN / ENDIF

```vb
if Joystick1.Button1 then Keyboard.Space = true

if Joystick1.Button2 then
    Keyboard.Enter = true
    Mouse.LeftButton = true
endif
```

### 9.3 FOR / NEXT

```vb
dim i as long
for i = 0 to 15
    Debug.Print(i)
next i
```

Limites inclusivos (`0 to 15` executa 16 iterações), salvo erro ou interrupção de segurança.

### 9.4 SELECT CASE

```vb
select case modo
    case 0
        Keyboard.Space = true
    case 1
        Keyboard.Enter = true
    case else
        Keyboard.Escape = true
end select
```

### 9.5 WHILE / WEND, DO / LOOP

Desejados para a linguagem, **mas nunca podem monopolizar o runtime**. O interpretador deve checar periodicamente cancelamento e limite de instruções por ciclo.

### 9.6 Labels e GOTO

`GoTo` é permitido, inclusive por nostalgia do VB6. KKKK.

```vb
Inicio:
i = i + 1
if i < 10 then GoTo Inicio
```

Regras:
- Salto apenas dentro da aba principal ou da **mesma** `Sub`/`Function`.
- Não entrar no meio de outra função ou criar escopos inválidos.
- Laços infinitos devem terminar em erro de execução controlado por orçamento.

### 9.7 Sub e Function

Somente na aba de funções/procedimentos:

```vb
Function DeadZone(x As Double, dz As Double) As Double
    if Abs(x) < dz then Return 0
    Return x
End Function

Sub LiberarSaidas()
    Keyboard.Space = false
    Mouse.LeftButton = false
End Sub
```

**[PROPOSTA]** Utilizar `Return` para retornar valor. Definir posteriormente semântica completa de parâmetros, passagem por referência, recursão e escopos.

---

## 10. Tratamento de erros — comportamento definido

### 10.1 Erro não tratado

**DECISÃO FECHADA:** qualquer erro de execução **não tratado pelo script interrompe imediatamente a automação e aponta a linha** responsável. Não tentar novamente automaticamente no próximo ciclo.

A IDE exibe:
- linha/coluna quando disponível;
- código e descrição do erro;
- destaque no editor;
- estado `Erro`;
- log para diagnóstico.

Quando possível, as saídas pendentes do ciclo falho são descartadas, e teclas/botões injetados pelo programa são liberados com segurança.

### 10.2 Sintaxe inspirada no VB6

Comandos desejados:

- `On Error GoTo TrataErro`
- `On Error Resume Next`
- `On Error GoTo 0`
- `Resume`
- `Resume Next`
- `Resume Rotulo`
- `Err.Number`
- `Err.Description`
- `Err.Line`

Exemplo:

```vb
On Error GoTo TrataErro

valor = 100 / divisor
Keyboard.Space = true
GoTo Fim

TrataErro:
    Debug.Print(Err.Description)
    valor = 0
    Resume Next

Fim:
```

`On Error Resume Next` configura previamente uma forma de ignorar falhas recuperáveis; `Resume Next` dentro do tratador retoma a instrução seguinte àquela que falhou.

**[PROPOSTA]** No início de cada ciclo do loop principal, o tratador ativo volta ao estado inicial; funções usam tratadores locais por chamada. Erros internos graves, cancelamento e orçamento excedido **não** são mascaráveis por `On Error Resume Next`.

**[EM ABERTO]** Códigos de erro (`Err.Number`), propagação entre funções e regras exatas de `Resume` com erro repetido.

---

## 11. Objetos nativos, entradas e saídas

### 11.1 Filosofia OO

Adotar o estilo **VB6 / OO opcional**:

```vb
x = Abs(valor)
media = Max(a, b)
Keyboard.Space = Joystick1.Button1
```

Não obrigar `Math.Abs(...)`, instanciar classes ou trabalhar com herança. Classes são úteis **internamente** e para entidades nativas.

### 11.2 Objetos previstos

| Objeto | Uso |
|---|---|
| `Keyboard` | Ler e definir estados de teclas, com distinção clara entre entrada física e saída injetada |
| `Mouse` | Ler e controlar botões, movimento e rolagem |
| `Joystick1`, `Joystick2`, ... | Leitura de botões, eixos e hat/POV |
| `System` | FPS, intervalo, tempo decorrido e status |
| `Debug` | Mensagens e inspeção |
| `Err` | Informações de erro durante tratamento |

**[IMPORTANTE]** Quando a mesma entidade tiver entrada e saída (ex.: `Keyboard`), evitar que eventos sintéticos retornem como novos eventos físicos e provoquem recursão. O design deve distinguir origem/ownership internamente.

### 11.3 Funções nativas interessantes (posteriores ao núcleo mínimo)

- `Pressed(x)` / `Released(x)` — detectar bordas entre estados.
- `HeldDown(x, tempo)` — pressionamento prolongado.
- `Smooth(x, n)` — média móvel/filtro de amostras.
- `Delta(x)` — variação desde o ciclo anterior.
- `DeadZone(x, zona)` — ignorar pequena oscilação de eixo.
- `MapRange(x, ...)`, `Clamp`, `Abs`, `Min`, `Max`.

Funções com histórico devem ter estado interno **associado ao ponto de chamada**, para evitar misturar duas instâncias de `Smooth()` ou `Pressed()` no mesmo script.

---

## 12. Evolução para USB Raw HID / hardware (não implementar já)

O futuro backend poderá conectar-se a um **Pro Micro ATmega32U4** (USB HID, sem CDC), e permitir:

- Emular teclado/mouse/gamepads físicos por HID.
- Ler ADC, entradas digitais, pull-up.
- Acionar GPIO e PWM.
- Usar o mesmo script, com novos objetos (`SuperIO`, `Pin...`, etc.).

Princípio já acordado: **aplicativo captura estado físico no começo, executa o script e transmite o resultado no final**, sem transação USB bloqueante por linha. No futuro, o firmware Raw HID deve oferecer pacotes compactos e mecanismo de estado seguro se a comunicação parar.

O MVP não depende de microcontrolador; esta camada só orienta as interfaces do runtime e dos backends.

---

## 13. Testes e critérios de aceitação

### 13.1 Interpretador

- Um script com `dim`, atribuições e `if` executa continuamente.
- `for i = 0 to 15` executa **16 iterações** por entrada no laço.
- Array `x(0 to 15)` rejeita acesso fora do intervalo.
- `dim i as long` no loop mantém valor ao longo de ciclos, não é zerado em cada passagem.
- `'A'` é o número 65; não inicia comentário.
- `//` comenta uma linha e `/*` sem fechamento comenta até EOF.
- Sem parsing repetido a cada ciclo.
- Um laço infinito/`GoTo` repetitivo é cancelável e gera diagnóstico.

### 13.2 Ciclo e dispositivo

- Pressionar botão de joystick pode pressionar `Keyboard.Space`.
- Soltar o botão libera a tecla injetada.
- `Mouse.X`/`Mouse.Y` produzem movimento conforme a semântica definida para esses campos.
- FPS limitado não bloqueia a interface.
- Desconectar um controle não deixa teclas sintéticas presas.
- Ao parar ou ocorrer falha não tratada, liberar saídas ativas que pertencem ao aplicativo.

### 13.3 IDE

- Abas separadas de loop principal e funções.
- Snippet `FOR` insere bloco completo no cursor.
- Realce de palavras-chave, comentários, números, strings e propriedades.
- Painel mostra dispositivos e estados atualizados.
- Falha de sintaxe ou erro não tratado **para** o script e destaca a linha correspondente.

### 13.4 Limitações documentadas

- `SendInput` não garante funcionar em toda aplicação ou jogo (privilégios, jogos que usam entrada própria, bloqueios do sistema).
- `SDL3` não garante que todo periférico de qualquer fabricante terá mapeamento completo; manter APIs de leitura extensíveis.
- Windows é a plataforma-alvo inicial; portabilidade posterior não implica suporte imediato a todos os recursos nativos.

---

## 14. Plano incremental para o agente

### Entrega 1 — Esqueleto funcional

- Criar aplicação Windows com estrutura da IDE, incluindo duas abas, Run/Stop, FPS, painéis vazios ou simulados.
- Implementar lexer + parser + AST com `dim`, expressões, atribuição e `if`.
- Implementar runtime cíclico, cancelamento e diagnósticos por linha.
- Testes automatizados das regras básicas.

**Resultado verificável:** botão Executar roda um script simples que atualiza variáveis, e Parar interrompe imediatamente.

### Entrega 2 — JoyToKey scriptado

- Entrada real de teclado, mouse, joystick/gamepad.
- Saída real de teclado e mouse por software.
- Monitor e mapeamentos simples.
- Garantir soltura de teclas/botões e lidar com dispositivo desconectado.

**Resultado verificável:** um botão de joystick mapeado por script pressiona e solta uma tecla.

### Entrega 3 — Linguagem utilizável

- Arrays, `for`, `select case`, `while/do`, `goto` com proteção contra loops infinitos.
- Aba de `Sub`/`Function`, `Static`, parâmetros e chamadas.
- `On Error`, `Resume`, objeto `Err` e localização de erros.
- Snippets e autocompletar contextual.

### Entrega 4 — Refinamento

- `Date`, recursos avançados de `String`, conversões mais completas.
- Funções nativas de borda/filtro/mapa.
- Monitor de performance e debug avançado.
- Preparação da interface de backend Raw HID.

**Regra de trabalho:** não implementar todas as etapas de uma vez; manter compilável, testável e demonstrável a cada entrega.

---

## 15. Questões ainda em aberto — não inventar decisões

1. **Semântica de saída:** estado padrão de uma tecla não atribuída no ciclo seguinte; conflito entre duas atribuições e atualização parcial.
2. **Mouse:** significados exatos de `Mouse.X`, `Mouse.Y` e scroll (deslocamento relativo, posição absoluta ou ambos).
3. **Tipos numéricos:** promoção, overflow, divisão inteira, igualdade (`=` vs `==`), operadores bit a bit e coerção entre `Boolean` e número.
4. **Strings:** regras completas de Unicode, indexação, métodos e escapes.
5. **Arrays:** limites calculados em runtime, redimensionamento, parâmetros de array e multidimensionais.
6. **Funções:** parâmetros por valor/referência, recursão, escopo, ordem de avaliação.
7. **Tratamento de erro:** catálogo de números, propagação e caso de falha dentro do handler.
8. **Arquivos:** extensão e formato de projeto/serialização das duas abas; nome definitivo do aplicativo.
9. **Dispositivos:** nomes canônicos, identificação estável quando dois controles iguais são conectados e formato dos valores de eixos.
10. **Persistência ao reiniciar/editar script:** inicialmente reinicializar estado ao iniciar nova execução é uma escolha razoável, mas precisa ser formalizada.

O agente pode apresentar decisões recomendadas para esses itens, mas **não deve tratá-las como requisitos já aprovados**.

---

## 16. Resumo para o agente implementador

> Desenvolva um **JoyToKey programável para Windows** com linguagem própria inspirada no GlovePIE/BASIC. O editor tem duas abas lógicas: **Loop Principal** (executada ciclicamente) e **Funções e Procedimentos** (somente declarações). A linguagem usa `//`, `/* ... */`, caracteres `'A'` como números e os tipos Byte/Integer/Long/Float/Double/Boolean/Date/String. O motor captura entradas, executa a AST não bloqueante, consolida e envia saídas, respeitando 30/60/120 FPS ou ilimitado. O MVP lê teclado/mouse/gamepads e injeta teclado/mouse via Windows, sem drivers próprios. A IDE possui dispositivos à esquerda, editor central, snippets/ajuda à direita e console/erros embaixo. **Qualquer erro não tratado deve parar imediatamente e destacar a linha do erro.** Priorize uma primeira entrega funcional em vez de implementar todo o escopo futuro.
