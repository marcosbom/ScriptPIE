# Código do projeto: Funções e Procedimentos, SPI e SPX

A aba **Funções e Procedimentos** contém o código `functions` do `.spie`. Não há seletores de arquivo ou de rotina. **Shift+F2** continua indo à declaração, inclusive em um `.spi` ativo; a IDE abre o arquivo incluído em outra aba, somente leitura, quando necessário para navegação ou depuração.

**Novo projeto** (Ctrl+N) abre um projeto em branco. Se houver alterações de código, a IDE oferece salvar, descartar ou cancelar. **Salvar como .spi…**, no rodapé de **Funções e Procedimentos**, exporta somente o texto da aba em UTF-8, sem alterar o `.spie` nem remover o código original.

## Dependências pelas propriedades do projeto

Em **Projeto → Propriedades… → Dependências**, selecione arquivos `.spi` e `.spx` do catálogo Global. A seleção é salva no `.spie` e carregada antes das diretivas ativas da Inicialização, sem importar duas vezes o mesmo nome. Ao executar, a pasta do projeto e suas subpastas `Include` e `Library` têm precedência sobre o catálogo Global. Um item já registrado continua visível quando sai do catálogo; confira o caminho resolvido na coluna de status.

**Aceitar versão atual** registra o SHA-256 do arquivo resolvido (também da DLL direta no caso de SPX). O runtime standalone, a assistência da IDE e a exportação usam a mesma lista de dependências. A exportação valida os arquivos obrigatórios antes de criar o `.exe`. As diretivas continuam disponíveis para importações condicionais e controle de macros.

## Diretivas na Inicialização

```vb
#Define UsarFiltro
#IfDef UsarFiltro Then
#Include "Filtros.spi"
#Library "FunNovas.spx"
#EndIf
```

`#Include "Nome.spi"` (e subpastas relativas seguras como `"Forms/FrmHud.spi"`) procura o arquivo em ordem de precedência:
1. `./<arquivo>` — mesma pasta do projeto `.spie` (`[Projeto]`)
2. `./Include/<arquivo>` — pasta `Include` local do projeto (`[Projeto/Include]`)
3. `<ExeDir>/Include/<arquivo>` — pasta `Include` global ao lado de `ScriptPIE.exe` (`[Global]`)

Em projetos ainda não salvos, os níveis locais são ignorados e a busca vai direto para a pasta global. Quando o mesmo nome existe em mais de um nível, o arquivo local vence o global (shadowing). A IDE oferece autocompletar e ajuda contextual indicando a origem resolvida. O `.spi` é código BASIC em UTF-8, sem cabeçalho, com as mesmas declarações aceitas em **Funções e Procedimentos**: rotinas, módulos, classes, constantes, `Type` e `Enum` podem coexistir.

Só as diretivas em ramos ativos acessam arquivos. A mesma importação, repetida com ou sem diferença de maiúsculas, entra uma vez. Use apenas o nome do arquivo, sem caminhos. `#Define Nome` vale 1; `#Define Nome = valor` aceita um inteiro com sinal, `True`/`False` ou macro anterior. Comparações precedem `And`, `Or` e `Xor`, nessa ordem; parênteses agrupam. Zero é falso. `#If`, `#IfDef` e `#IfNDef` aceitam `#ElseIf`, `#Else` e `#EndIf`; somente o primeiro ramo verdadeiro é usado.

## Estado isolado dos includes

Uma rotina ou classe de um `.spi` só acessa diretamente variáveis declaradas no mesmo arquivo, além de parâmetros, locais e membros da instância que recebe. Isso vale para escalares, arrays e referências de objetos. Uma variável de outro `.spi` ou do `.spie` não é acessível diretamente, mesmo que seja `Public` e mesmo que seja usada com o nome do módulo.

O projeto principal pode ler e escrever variáveis públicas de um include e passar valores ou referências por parâmetro. Se um `.spi` for exportado de **Funções e Procedimentos** e tiver passado a precisar de uma variável da Inicialização, mova o estado para o próprio `.spi` ou passe a variável explicitamente para sua `Sub` ou `Function`. `#Include` só é aceito na Inicialização do projeto, sem aninhamento.

## Bibliotecas nativas: `#Library`

`#Library "FunNovas.spx"` lê um manifesto `SPX/1` seguindo a mesma ordem hierárquica:
1. `./<arquivo>` — mesma pasta do projeto `.spie` (`[Projeto]`)
2. `./Library/<arquivo>` — pasta `Library` local do projeto (`[Projeto/Library]`)
3. `<ExeDir>/Library/<arquivo>` — pasta `Library` global ao lado de `ScriptPIE.exe` (`[Global]`)

A DLL indicada por `Binary "..."` dentro do `.spx` é buscada na ordem:
1. `./<arquivo>` — mesma pasta do projeto `.spie` (`[Projeto]`)
2. `./Library/<arquivo>` — pasta `Library` local do projeto (`[Projeto/Library]`)
3. `<ExeDir>/Library/<arquivo>` — pasta `Library` global ao lado de `ScriptPIE.exe` (`[Global]`)
4. Locais padrão do sistema (`System32`, diretório do Windows e `PATH`) (`[Sistema]`)

Em projetos ainda não salvos, os níveis locais são pulados. O manifesto define constantes (`Enum`), namespaces de rotinas sem estado (`Module`), funções (`Function`), procedimentos sem retorno (`Sub`) e objetos nativos (`Object`) com três modos de instanciação. Comentários `//` no manifesto servem de documentação contextual na IDE. `#LoadLibrary` e `#LoadObject` foram substituídos por `#Library`.

```text
// Exemplo de manifesto SPX/1
SPX/1
Binary "FunNovas.dll"
StringCode UTF8

Enum ModoContador
    Linear = 0
    Dobrado = 1
End Enum

Module Utilitarios
    Function Calcular(ByVal X As Long, Optional ByVal Passo As Long = 1) As Long Alias "spx_calcular"
    Sub Anotar(ByVal X As Long) Alias "spx_anotar"
End Module

// Instanciável apenas (As New)
Object ContadorNativo Create "spx_criar" Destroy "spx_fechar"
    Property Let Prefixo(ByVal Texto As String) Alias "spx_set_prefixo"
    Property Get Prefixo() As String Alias "spx_get_prefixo"
    Sub Somar(ByVal X As Long, Optional ByVal Peso As Long = 1) Alias "spx_somar"
    Function Valor() As Long Alias "spx_valor"
End Object

// Instância padrão + As New
Object Canal Default Create "spx_canal_new" Destroy "spx_canal_del"
    Function Ler() As Double Alias "spx_canal_ler"
End Object

// Singleton (somente instância padrão; As New e Dim As são rejeitados na compilação)
Object ServicoUnico Singleton Create "spx_srv_new" Destroy "spx_srv_del"
    Sub Executar() Alias "spx_srv_run"
End Object
```

Modos de `Object`:
- `Object Nome Create "..." Destroy "..."` — somente instanciável (`Dim X As New Nome`, `Set`, `Nothing`).
- `Object Nome Default Create "..." Destroy "..."` — expõe instância padrão criada sob demanda (`Nome.Membro`, `With Nome`, `Set X = Nome`) e também aceita `As New Nome`.
- `Object Nome Singleton Create "..." Destroy "..."` — somente instância padrão (`Nome.Membro`, `With Nome`); `As New Nome`, `New Nome`, `Dim X As Nome` e parâmetros/campos/retornos `As Nome` são erro de compilação.

Funções, procedimentos, propriedades (`Property Get`/`Property Let`) e métodos aceitam parâmetros escalares `ByVal` (`Byte`, `Short`, `Integer`, `Long`, `Float`, `Double`, `Boolean`), `Optional ByVal Nome As Tipo = Padrao`, `String` (`ByVal` ou `ByRef`, conforme `StringCode`) e arrays numéricos (`ByRef Dados() As <Tipo>`). Funções e `Property Get` retornam qualquer tipo escalar ou `String`. Em arrays numéricos, a DLL recebe o endereço do primeiro elemento do array original sem cópia; declare o comprimento em outro parâmetro e trate limites no código nativo. `Create` não recebe argumentos e retorna um identificador `Long` da instância; `Destroy` recebe esse identificador e não retorna valor. A DLL recebe o identificador como primeiro parâmetro de cada método ou propriedade, antes dos parâmetros declarados no manifesto. O runtime despacha criação, propriedades, métodos e destruição diretamente ao export, sem executar corpo BASIC intermediário, e publica automaticamente snapshots de `Property Get` no Watch.

### Provider SPX: entradas e saídas do ciclo

Uma biblioteca pode registrar `Provider "nome_do_export"` no cabeçalho `SPX/1`, depois de `Binary` e antes das declarações. O provider existe durante toda a execução, mesmo antes de qualquer `As New` ou acesso a uma instância padrão. Exemplo:

```text
SPX/1
Binary "Controle.dll"
Provider "controle_ciclo"

Object Controle Default Create "controle_criar" Destroy "controle_destruir"
    Property Get A() As Boolean Alias "controle_a" Button "controle_a_id"
    Sub Vibrar(ByVal Intensidade As Long) Alias "controle_vibrar"
End Object
```

A ABI C está em [`src/Common/SpxCycle.h`](../src/Common/SpxCycle.h). O export do provider usa a assinatura `PieSpxCycleProvider`: recebe um ponteiro para o identificador da sessão e o evento da fase. Em `START`, atribui o identificador; nas demais fases ele é o mesmo. A DLL confere `size` e `abi`, retorna `0` em sucesso ou o código de erro ScriptPIE, e não deixa exceções atravessarem a ABI. Os callbacks e o ponteiro do evento valem somente durante a chamada.

| Fase | Contrato |
|---|---|
| `START` | Abre a sessão. Em caso de falha, a DLL libera os recursos que chegou a adquirir. |
| `CAPTURE` | Corre antes da captura do host. Congela entradas e inventário para o ciclo, mesmo que ainda não existam instâncias BASIC. Use `add_button` para acrescentar amostras temporais ao snapshot. |
| `CHECKPOINT`, `ACCEPT`, `ROLLBACK` | Guardam, descartam ou restauram somente as saídas staged de uma operação BASIC. Os checkpoints podem ser aninhados e são identificados por `event->checkpoint`. Um rollback externo também desfaz escritas aceitas em operações internas. |
| `AFTER_TIMERS` | Depois da última callback `Timer.Execute` e antes da consolidação das saídas. Prepara o lote final sem enviar efeitos ao hardware. |
| `PUBLISH` | Envia o lote de uma execução bem-sucedida. IDE, standalone e headless usam a mesma sequência. |
| `ABORT` | Descarta o lote e checkpoints pendentes após falha, cancelamento ou um ciclo abandonado. Deve aceitar uma captura incompleta. |
| `PAUSE`, `RESUME` | Suspendem e reativam a sessão. A DLL deve neutralizar saídas físicas durante a pausa; um novo `PUBLISH` determina o próximo lote. |
| `STOP` | Libera a sessão e neutraliza as saídas restantes, inclusive se a execução parou durante uma pausa. Os `Destroy` dos objetos são chamados antes. |

Na fase de inicialização, `event->flags & PIE_SPX_INITIALIZATION` identifica a captura, execução da aba Inicialização e publicação iniciais, sem despacho de timers. `event->cancelled(event->host)` permite verificar cancelamento durante operações demoradas. Falhas ao preparar um lote impedem sua publicação; efeitos já enviados a um dispositivo durante `PUBLISH` não são reversíveis pelo Core. A DLL responde por neutralização, desconexão e descarte de comandos obsoletos.

`Provider "export" HostServices` acrescenta `event->service` à ABI do evento. Durante `START`, o provider pode pedir um serviço por identificador e versão; se o host não o oferecer, retorna `nullptr`. Os providers de XInput e DualShock usam esse suporte para compartilhar os serviços de hardware do host Windows com o painel Dispositivos, sem uma segunda captura de eventos. Os serviços dos controladores são internos à distribuição e usam a mesma ABI C++ do host. Providers sem `HostServices` continuam recebendo o tamanho anterior do evento.

Os exports declarados em um manifesto com `Provider` recebem `int64_t session` como primeiro argumento. `Create` recebe em seguida `int64_t is_default` (`1` para a instância padrão, `0` para `As New`) e retorna o identificador do objeto. Os métodos, as propriedades e `Destroy` recebem em seguida o identificador do objeto, e depois os argumentos declarados. Essas rotinas pertencem à execução principal, não à `Thread`. Manifestos sem `Provider` mantêm a ABI anterior, inclusive o `Cycle` opcional por objeto; `Cycle` e `Provider` não são usados no mesmo manifesto.

`Button "export"` marca um `Property Get ... As Boolean` somente leitura para uso com `Pressed`, `Released`, `PressCount`, `ReleaseCount`, `HeldDown` e `HeldTime`. O export recebe `(int64_t session, int64_t object)` e retorna a chave positiva da amostra registrada em `CAPTURE`, ou `0` se não há controle vinculado/conectado. Cada chave pode ser enviada uma vez por captura, até 8192 amostras por provider. Preserve a chave entre ciclos do mesmo botão e altere `generation` ao trocar de conexão; uma amostra ausente ou uma nova geração não cria uma borda falsa. As contagens são deltas desde a captura anterior e `held_ns`, se informado, está em nanossegundos. Getters de providers e exports de chave devem ler o snapshot sem consumir eventos nem consultar o hardware: a IDE também chama getters para exibir o Watch.

### Protocolo nativo, `String` e suporte dinâmico na IDE

- Qualquer manifesto `.spx` que declare parâmetro ou retorno `String` **deve** declarar `StringCode ANSI`, `StringCode Unicode` ou `StringCode UTF8` logo após `Binary "..."`.
- **`StringCode Unicode`** (`wchar_t*` / UTF-16) e **`StringCode ANSI`** (`char*` / CP1252-ACP): quando coincidem com `Option String Code` do projeto, emprestam o buffer diretamente (zero-copy em `ByRef` e acesso direto ao buffer com terminador NUL). Quando diferem do projeto, `ByVal String` e retorno `As String` fazem conversão estrita (erro 1005 em caractere não representável, sem substituição silenciosa) e `ByRef String` é rejeitado na compilação (erro 1005).
- **`StringCode UTF8`** (`const char*` UTF-8): funciona em projetos `Unicode` e `ANSI` com conversão estrita para/de `Option String Code` (erro 1005 em UTF-8 inválido ou caractere não representável em ANSI); `ByRef String` não é permitido em `UTF8` (use `ByVal String`, retorno `As String` ou `ByRef Dados() As Byte`).
- **`StringCode SizedUnicode`**: como `Unicode`, mas cada argumento `String` é seguido por seu comprimento em bytes (`int64_t`), e um retorno escalar `As String` recebe um argumento final `int64_t*` para informar o comprimento em bytes do ponteiro retornado. Isso permite validar e transportar unidades NUL internas sem truncamento.
- Retornos `As String` copiam imediatamente a string terminada em NUL antes da instrução seguinte; o runtime nunca chama `free()` no ponteiro retornado (a DLL ou a instância do `Object` mantém a posse do buffer).
- **Hooks opcionais da DLL:** se a DLL exportar `int32_t spx_last_error(const char** msg)` e/ou `void spx_set_pulse(int32_t(*cb)(void*), void* ctx)`, o carregador integra automaticamente erros BASIC (`On Error Resume Next`), orçamento de ciclo (1001) e cancelamento cooperativo (1002). DLLs comuns de terceiros não precisam exportar esses símbolos.
- **IDE dinâmica:** autocompletar, formatação canônica, ajuda contextual e `With` são alimentados diretamente pelos manifestos `#Library "*.spx"` ativos no projeto — sem tabelas fixas no Core ou na IDE. `Filter.spx`, `Mahony.spx`, `Madgwick.spx` (`dsp.dll`) e `Regex.spx` (`regex.dll`) usam exclusivamente esse mecanismo; sem `#Library`, eles não existem para o script.

## Rotinas públicas e privadas

No nível principal de **Funções e Procedimentos** ou de um `.spi`, `Public Function` e `Public Sub` ficam disponíveis ao projeto inteiro. `Function` e `Sub` sem modificador continuam públicas. `Private Function` e `Private Sub` só podem ser chamadas pelo código daquele mesmo fonte. Uma rotina pública pode oferecer uma interface para suas auxiliares privadas. Dois arquivos podem ter auxiliares privadas com o mesmo nome; dentro de cada arquivo, a auxiliar local tem preferência. `Public:` e `Private:` em `Class` e `Module` continuam definindo a visibilidade dos membros.

Comentários `//` seguidos ou um bloco `/* … */` imediatamente acima de uma declaração documentam funções, procedimentos, classes e métodos. A IDE mostra o texto ao clicar no nome e uma prévia ao passar o mouse pelo nome da declaração ou pelo local em que ele é usado. Uma linha vazia entre o comentário e a declaração desfaz a associação.

```vb
// Calcula o fatorial de um inteiro não negativo.
Private Function Fatorial(ByVal n As Integer) As Long
    If n <= 1 Then
        Fatorial = 1
    Else
        Fatorial = (Long)n * Fatorial(n - 1)
    End If
End Function

Public Function FatorialDe(ByVal n As Integer) As Long
    Return Fatorial(n)
End Function
```

O Loop chama `FatorialDe(5)` e recebe `120`. A chamada direta a `Fatorial(5)` só está disponível dentro do fonte que a declarou.

## Variáveis de módulo e classes privadas

No nível principal da aba **Funções e Procedimentos**, de um `.spi` ou de um `Module`, `Dim Nome As Tipo` equivale a `Private Nome As Tipo`. Num `Module Nome`, somente as rotinas desse módulo podem acessar o estado privado. Fora de um `Module` nomeado, o escopo é o próprio fonte. Dentro de uma rotina, `Dim` continua sendo local à chamada.

`Public Nome As Tipo` no nível de módulo deixa a variável disponível ao código do projeto principal. A regra de isolamento continua valendo para os `.spi`. Membros públicos de um `Module` nomeado são acessíveis como `Modulo.Nome` e, se não houver conflito, como `Nome`. Use o nome qualificado quando módulos diferentes expuserem a mesma variável. A visibilidade de uma variável de módulo é definida na sua declaração; `Dim` é privado mesmo depois de `Public:`.

O armazenamento é criado uma vez por execução, antes da aba **Inicialização**. As variáveis recebem primeiro o valor padrão do tipo, depois são avaliados os inicializadores explícitos em ordem de declaração. `As New` cria a instância no início da execução; acessar uma referência `Nothing` não a recria. Valores persistem entre ciclos e são reinicializados no próximo **Executar**.

```vb
Module Contadores
    Dim Interno As Long
    Public Total As Long
    Function Incrementar() As Long
        Interno++
        Total++
        Return Interno
    End Function
End Module
```

`Private Class Nome` só pode ser referenciada pelo fonte que a declarou, inclusive em `As Nome`, `As New Nome` e `New Nome`. Classes com o mesmo nome podem ser privadas em fontes diferentes. `Class` sem modificador e `Public Class` são visíveis ao projeto. Uma variável, assinatura ou propriedade pública não pode expor uma classe privada fora do seu fonte. `Public:` e `Private:` no corpo de uma classe continuam controlando seus membros.

## Módulos e classes

Um `.spi` pode conter rotinas compartilhadas e blocos `Module Nome`, com variáveis, `Sub`, `Function`, `Const` e `Enum`. `Public:` e `Private:` controlam a visibilidade; de fora do módulo, use `Nome.Membro`. Um `.spi` também pode declarar classes, como `Class DemoGuarda` em `DemoProjeto.spi`. Classes começam na seção privada e aceitam campos de valor com inicializador constante, campos de referência para outras classes, construtor e métodos. O acesso explícito ao objeto corrente é `This.Campo`.

```vb
Class GuardaSinal
Public:
    Sub Initialize()
        Ocupados++
    End Sub

    Sub Terminate()
        Ocupados--
    End Sub
End Class
```

`Dim Guarda As New GuardaSinal()` cria a instância na primeira execução daquela declaração no escopo e encaminha os argumentos a `Initialize`. `Dim Outra As GuardaSinal` começa como `Nothing`. `Set Outra = Guarda` compartilha a instância; `Set Outra = New GuardaSinal()` cria outra; `Set Outra = Nothing` libera só a referência de `Outra`. Use `Is Nothing`, `Is Not Nothing` ou `Outra Is Guarda` para comparar referências. Acessar um membro de `Nothing` dá erro 91.

`Dim` numa rotina libera sua referência ao sair da chamada, inclusive por erro. No Loop ela é liberada ao final do ciclo; `Static` e `Public` podem manter a referência até o fim da execução. `Terminate()` roda quando a última referência é liberada, sem parâmetros. Um filho compartilhado pode sobreviver ao objeto que o criou. Referências fortes em ciclo se mantêm até o fim da execução; use `Set ... = Nothing` para desfazer o ciclo antes, se necessário. `Sub New` e `Sub Destroy` continuam aceitos como aliases de `Initialize` e `Terminate`.

Classes são aceitas em parâmetros BASIC tipados e retornos escalares: `ByVal` copia a referência, enquanto `ByRef` pode redirecionar a variável passada. Para retornar um objeto, use `Return Objeto` ou `Set NomeDaFuncao = Objeto`.

## Definições locais em Sub e Function

Use `#DefSub` para uma operação local usada como instrução e `#DefFunc ... As Tipo` quando a operação devolve um valor. Escreva o corpo em linhas normais e feche com `#EndDef`. A definição fica no nível principal do corpo da rotina e é visível em toda essa rotina, inclusive em outras definições locais do mesmo corpo. **Ir à declaração** (Shift+F2) pode localizar a definição pela chamada.

```vb
Public Sub OrdenarPar(ByRef Dados() As Long)
    #DefSub Troca(ByRef A As Long, ByRef B As Long)
        Dim Temp As Long = A
        A = B
        B = Temp
    #EndDef
    Dim I As Long = LBound(Dados)
    If I < UBound(Dados) Then
        If Dados(I) > Dados(I + 1) Then Troca(Dados(I), Dados(I + 1))
    End If
End Sub
```

A chamada leva um bloco já vinculado pelo compilador. Cada execução tem seus próprios parâmetros e variáveis `Dim`. Os argumentos são avaliados uma vez, da esquerda para a direita; `ByRef` exige um destino gravável do mesmo tipo, inclusive um elemento de array. Passe as variáveis da rotina externa pelos parâmetros. Em `#DefFunc`, use `Return Valor` ou atribua ao nome da definição. `Return` e `Exit Sub`/`Exit Function` saem da definição. A expansão recursiva é diagnosticada na compilação.

## Listas e dicionários tipados

`Dim L As New List(Of Long)` cria uma lista com índice base zero. Use `Add(Valor)`, `Insert(Índice, Valor)`, `RemoveAt(Índice)`, `Clear()` e `Count`. `L(Índice)` lê ou atualiza um item. `For Each` visita uma cópia dos itens na ordem da lista; numa lista de arrays, percorra os índices.

`Dictionary(Of K, V)` associa uma chave `String` ou `Long` a um valor. `AddNew(Chave, Valor)` insere e rejeita duplicatas. `D(Chave) = Valor` atualiza uma chave existente. `Delete(Chave)` retorna se removeu a entrada; `ContainsKey(Chave)` testa a existência; `TryGet(Chave, Destino)` retorna se encontrou a entrada e só então copia o valor para o destino. `D.Keys` é um snapshot `K()`; percorra as chaves para pesquisar pelas colunas de um `Type`.

```vb
Dim D As New Dictionary(Of String, Long())(vbTextCompare)
Dim Dados(-2 To 5) As Long
Dados(-2) = 42
D.AddNew("DADOS", Dados)
Debug.Print(D("dados")(-2))

For Each Nome As String In D.Keys
    Debug.Print(Nome)
Next
```

O padrão para texto é `vbBinaryCompare`. Passe `vbTextCompare` no construtor para usar a comparação textual do ambiente. Valores escalares, `String`, `Type` de layout fixo e arrays unidimensionais desses tipos são armazenados por valor. `D(Chave).Campo` lê ou atualiza um campo do registro; `D(Chave)(Índice)` acessa um array na entrada. Copiar um array inteiro para uma variável mantém seus limites e permite editar a cópia separadamente. Se a entrada for `String`, `D(Chave)(1)` lê sua primeira unidade de texto, assim como `Texto(1)` ou `Trim(Texto)(1)`. A leitura começa em 1 e usa unidades ANSI ou UTF-16, conforme `Option String Code`.

`Save(Caminho)` grava o formato binário versionado da coleção. `Load(Caminho)` confere tipo, layout, `Option String Code` e conteúdo antes de substituir tudo; o arquivo também restaura o modo de comparação. Se falhar, o conteúdo anterior permanece. Os arquivos usam o mesmo mecanismo de caminhos da API `Files`.

## Propriedades

```vb
Property Get AudioSynth() As Long
    AudioSynth = mvarAudioSynth
End Property

Property Let AudioSynth(ByVal Valor As Long)
    mvarAudioSynth = Valor
End Property
```

`X.AudioSynth = 42` chama `Let`; `Valor = X.AudioSynth` chama `Get`. O getter pode atribuir ao nome da propriedade ou usar `Return`. O getter não recebe parâmetros; o setter recebe um valor escalar obrigatório. Quando houver ambos, os tipos devem coincidir. Um `Get` sem `Let` é somente leitura. A visibilidade vem de `Public:` ou `Private:`.

Para referências, use `Property Get` tipado com a classe e `Property Set` com um parâmetro do mesmo tipo. O `Get` pode devolver um filho existente ou criá-lo sob demanda:

```vb
Class Painel
Private:
    Atual As GuardaSinal
Public:
    Property Get Filho() As GuardaSinal
        If Atual Is Nothing Then Set Atual = New GuardaSinal()
        Set Filho = Atual
    End Property

    Property Set Filho(ByVal Valor As GuardaSinal)
        Set Atual = Valor
    End Property
End Class
```

```vb
Dim Janela As New Painel()
Dim Copia As GuardaSinal
Set Copia = Janela.Filho
Set Janela.Filho = New GuardaSinal()
```

Quando só há `Get`, o usuário ainda pode guardar a referência, mas não trocar o filho pela propriedade. O autocomplete segue o tipo de cada campo e getter numa cadeia como `Raiz.Painel.Filho.` e respeita `Public:`/`Private:`.

Veja `examples/Projeto_Modular.spie`. O exemplo usa `examples/include/DemoProjeto.spi`, que acompanha `Include` no pacote portátil. Em um build de desenvolvimento, copie o arquivo para `build/bin/Include` para usar o exemplo.
