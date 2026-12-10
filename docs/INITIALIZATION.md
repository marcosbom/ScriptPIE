# Inicialização e escopos

A aba **Inicialização** aparece antes do Loop Principal e de Funções e Procedimentos. Ela roda uma vez por execução, antes do ciclo 0. Pausar e continuar conserva a execução. Parar e executar novamente cria uma nova sessão e roda a preparação de novo.

## Visibilidade

| Local | Declaração | Visibilidade e duração |
| --- | --- | --- |
| Inicialização | `Public Nome As Tipo [= valor]` | Variável mutável disponível no Loop e nas rotinas. Persiste até Parar. Aceita arrays, incluindo `Public Dados() As Byte`. |
| Inicialização | `Public Const Nome [As Tipo] = expressão` | Constante do projeto, calculada na compilação; por exemplo, `Public Const Baud As Long = 115200`. |
| Inicialização | `Dim` ou `Const` | Nome privado da aba. O estado mutável é descartado assim que a Inicialização termina. |
| Loop | `Dim`, `Static` ou `Const` | Nomes privados do Loop. `Dim` é reinicializado a cada ciclo (inclusive arrays); `Static` conserva o valor. `Const` é avaliada na compilação. |
| Sub ou Function | `Dim`, `Static` ou `Const` | Nomes privados da rotina. `Dim` é local à chamada; `Static` conserva o valor entre chamadas. |

`Public` e `Public Const` de dados ficam no nível principal da Inicialização, fora dos blocos. `Public Dim` é aceito como sinônimo de `Public`. Declarações de rotinas, tipos e imports nativos seguem suas regras próprias. Uma `Const` declarada no nível de módulo da aba Funções é visível às rotinas dessa aba. Um `Public Const` pode referenciar outros `Public Const`, mas não variáveis nem constantes privadas de outra aba. Para passar um valor privado a uma rotina, use um parâmetro.

No Loop, `Dim n As Long = expressão` avalia a expressão quando a declaração é alcançada pela primeira vez no ciclo. Sem inicializador, usa o padrão do tipo. Um array dinâmico declarado com `Dim` volta a ficar sem dimensões no ciclo seguinte. Para acumular dados entre ciclos, use `Static`. O Watch ainda pode mostrar os valores do último ciclo concluído.

## Serial e HID

Liste, selecione e abra no código de Inicialização. Declare a instância `As New Serial` ou `As New HID` como `Public` se o Loop ou uma rotina precisar usá-la. Exemplo: `examples/Inicializacao.spie`; ele lista as portas COM no Log e deixa a abertura comentada até você escolher a porta.

As portas e sessões HID pertencem à execução e são fechadas ao parar ou se a Inicialização falhar sem tratamento. O Loop não começa em caso de falha não tratada. O código de preparação tem orçamento e cancelamento próprios. Atribuições de saída de teclado e mouse são reservadas ao Loop; `System.FPS` pode ser definido na inicialização.

## Depuração

F8 com o programa parado pausa antes da primeira instrução executável: na Inicialização ou no início do ciclo 0, se não houver instrução anterior. Declarações que possuem inicializador também são pontos de pausa; em `Public Dados As String = Files.ReadText(Caminho)`, a leitura só ocorre ao avançar ou continuar. Se estiver pausado na Inicialização, **1 ciclo** termina a preparação e pausa no início do ciclo 0, respeitando breakpoints.
