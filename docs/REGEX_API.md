# Regex — motor de padrões Voodoo

## Objeto da execução

Regex é um objeto nativo do Core, independente de Qt/Windows e próprio de cada execução. Seu estado permanece entre ciclos e é novo a cada Run. O dialeto é o motor completo da referência Voodoo; não há propriedade Mode nem motor de tokens separado.

```vb
Regex.Text = "Sensor=123"
If Regex.Matches("Sensor=#{3}") Then Debug.Print("Valido")

Regex.Text = "Valores: -12.5, 23.75 e 8.2"
While Regex.Search("#{1,3}.#{1,2}")
    Debug.Print(Regex.Index)
    Debug.Print(Regex.Length)
    Debug.Print(Regex.Value)
Wend
```

## Instâncias — As New Regex

A instância padrão `Regex` continua pronta para uso. `Dim Busca As New Regex` cria outra instância, com Text vazio, IgnoreCase=False, resultado vazio e cursor/cache próprios. Objetos separados podem processar fontes diferentes ou ser aninhados.

```vb
Dim Numeros As New Regex
Dim Letras As New Regex
Numeros.Text = "A12 B34"
Letras.Text = "abc XYZ"
Letras.IgnoreCase = True
While Numeros.Search("#+")
    Debug.Print(Numeros.Value)
Wend
If Letras.Matches("[a-z]+ [a-z]+") Then Debug.Print("letras")
```

Todos os membros da tabela abaixo também funcionam sobre o nome declarado. No Loop, a declaração cria quando alcançada pela primeira vez e conserva a identidade entre ciclos. Dim local cria por chamada; Static conserva entre chamadas. Novo Run cria um Runtime novo.

`Dim R As Regex` começa sem instância: acessar um membro gera erro 91. Pode receber outra referência, inclusive a instância padrão: `R = Regex`. Atribuição e ByVal copiam a referência ao mesmo objeto; não clonam texto/estado. ByRef permite reatribuir a variável do chamador. Funções BASIC podem retornar `As Regex`; a instância sobrevive ao escopo que a criou. Comparações de objetos aceitam somente igualdade/desigualdade por identidade e entre objetos do mesmo tipo.

O receptor de Matches/Search é capturado antes de avaliar o argumento. Se esse argumento reatribuir a variável que nomeava o objeto, a operação termina no objeto original. Arrays de objetos, campos em Type packed, Optional de objeto e assinatura nativa/DLL de objeto não são aceitos.

Watch publica as propriedades das instâncias globais e dos locais visíveis na pausa. Ajuda, conclusão e formatação reconhecem instâncias declaradas e parâmetros As Regex. O Watch continua sem executar Search/Matches/Reset.

Exemplo: `examples/Regex_Instancias.spie`.

## Propriedades e métodos

| Membro | Tipo / contrato |
|---|---|
| Regex.Text | String gravável. A atribuição faz snapshot com semântica de valor e sempre reinicia a busca/resultados, mesmo ao atribuir o mesmo conteúdo. |
| Regex.IgnoreCase | Boolean gravável, padrão False. Ignora caixa ASCII A-Z conforme a referência. Alterar o valor reinicia a busca/resultados. Não é comparação NLS. |
| Regex.Index | Long somente leitura. Posição inicial base 1; zero após falha/reset. Resultado vazio final pode ter índice Len(Text)+1. |
| Regex.Length | Long somente leitura. Comprimento em unidades do armazenamento. |
| Regex.Value | String somente leitura. Trecho encontrado, independente do texto de origem; vazio após falha. |
| Regex.Success | Boolean somente leitura. Resultado da última operação Matches/Search. |
| Regex.Matches(padrao As String) As Boolean | Confere o texto completo, atualiza resultado e não altera o cursor de Search. |
| Regex.Search(padrao As String) As Boolean | Encontra e publica a próxima ocorrência, sem sobreposição. |
| Regex.Reset() | Reinicia o cursor e limpa o resultado; preserva Text, IgnoreCase e os padrões preparados. |

As propriedades String aceitam Len/LenB e leitura por índice, como Len(Regex.Value) e Regex.Text(1). Regex.Text passado a um parâmetro ByRef é um valor temporário, como as demais propriedades; a atribuição à propriedade é o caminho para atualizar o objeto.

## Dialeto

| Construção | Significado |
|---|---|
| literal | Unidade correspondente; ponto e parênteses são literais. |
| ? | Uma unidade qualquer, inclusive NUL. |
| * | Zero ou mais unidades quaisquer. Um asterisco final inclui todo o restante. |
| # | Um dígito ASCII de 0 a 9, aceitando um sinal menos opcional antes do bloco de dígitos. |
| [abc], [A-Z] | Conjunto ou intervalo de unidades. |
| [^abc], [!abc] | Conjunto negado. |
| []], [[] | Literais ] e [. |
| [*], [?], [#], [+], [|], [^], [!] | Forma de escrever esses metacaracteres literalmente. |
| ^ | Início absoluto de Text, quando aparece no início de uma alternativa. |
| $ | Final absoluto de Text, quando aparece no final de uma alternativa. |
| a|b | Alternativas, testadas na ordem escrita. Pipe dentro de classe é literal. |
| A+, [A-Z]+, #+ | Uma ou mais repetições. |
| A{m}, #{m,n}, [A-Z]{m,} | Repetições exatas, limitadas ou abertas, com 1 <= m <= n. |

As repetições são **possessivas**: não devolvem unidades para o restante do padrão. Por exemplo, #{1,2}2 não casa o texto 12; o primeiro bloco já consumiu os dois dígitos. O asterisco tem sua própria retomada para encontrar o restante do padrão. ? e * não recebem quantificadores +/{...}; esses caracteres seguintes mantêm seu papel literal nessa posição.

Não há escapes por barra invertida, grupos de captura ou sintaxe de regex convencional. Caracteres especiais literais são escritos em classes. Padrões malformados geram erro BASIC 5, em vez de serem confundidos com uma busca sem resultado.

## Busca sequencial

Search começa no início após atribuir Text, alterar IgnoreCase, chamar Reset ou trocar o padrão de Search. Repetir o mesmo padrão continua depois da ocorrência anterior. Ao esgotar, continua retornando False sem voltar ao começo. A falha limpa Index/Length/Value/Success; copie os resultados dentro do laço se precisar preservá-los.

Matches tem preparação própria e nunca reinicia/avança o cursor de Search, mesmo com outro padrão. O resultado publicado é sempre o da última operação.

Search com padrão vazio não encontra ocorrências, conforme a convenção Voodoo; Matches com padrão vazio confere texto vazio. Padrões não vazios podem produzir uma ocorrência vazia: nesse caso a próxima busca avança uma unidade. No limite final, a ocorrência vazia é emitida uma única vez. Isso também funciona sobre Text vazio, sem laço infinito.

## Armazenamento e execução

Text e padrão usam ANSI de 8 bits ou Unicode UTF-16 de 16 bits, conforme Option String Code. Índices e comprimentos seguem as mesmas unidades de Len e Texto(I). O motor usa o tamanho do cabeçalho, incluindo dados após NUL; não mede por strlen e não altera a String.

Alternativas, classes e repetições são preparadas e reutilizadas. Há um cache para Matches e outro para Search, com somente o último padrão de cada operação. A adaptação desktop remove o limite artificial de 100 repetições da referência Arduino; contagens explícitas aceitam até DWORD e o trabalho efetivo permanece limitado pelo texto.

Compilação e busca cooperam com cancelamento e orçamento BASIC de instruções (padrão 50000); não são tratadas como uma DLL sem polling. Trabalho longo pode produzir o erro fatal 1001 e Stop é consultado durante a varredura/retomadas. O descanso real mínimo de 1 ms continua após o trabalho do ciclo.

Padrão inválido, erro de tipo ou trabalho interrompido não publicam um resultado parcial nem avançam o cursor. Alterações concluídas do objeto não são desfeitas por um erro BASIC posterior, assim como variáveis/históricos. Watch, ajuda e tooltip só inspecionam snapshots; não executam Search ou Matches.

## Erros

- 5: membro/quantidade de argumentos/padrão inválido ou escrita em resultado somente leitura.
- 13: Text/padrão não String ou IgnoreCase não Boolean.
- 91: referência Regex ainda sem instância.
- 1001/1002: orçamento/cancelamento fatal, conforme o Core.

A gramática foi adaptada de C:\_Arduino\Regex\fullCoreIn.h e confrontada com os testes da referência em Regex.ino. O produto não depende de Arduino/PROGMEM. Exemplo executável: examples/Regex_Busca.spie.

## Validação

Foram aprovadas 21600 verificações próprias do motor, incluindo 121 casos importados da referência, um oráculo independente para combinações de curingas, cache, busca sequencial, ANSI/UTF-16, NUL, padrões inválidos, orçamento e cancelamento. A extensão As New foi conferida em instâncias independentes, persistência por ciclo, locais/Static, referências/retorno, reatribuição durante argumentos e snapshots. As 39 suítes de regressão passaram, incluindo ajuda/realce/formatação e o smoke da IDE. O fechamento dos controladores do editor foi ordenado antes da destruição do viewport/documento, com testes de assistência/snippets pendentes.

Regex_Busca.spie foi executado na IDE real: Matches=True, três ocorrências, primeiro índice 7 e último valor 8.2 com comprimento 3. O esgotamento publicou Success=False/Index=0. F12 e fechamento foram confirmados, com código de saída nativo 0. Evidências: docs/regex-verification.json e build/regex-gui-verification.json.

A demonstração de instâncias na IDE real manteve FonteA em 12/34, FonteB em 7 e Regex padrão em 9, sem interferência entre cursores. Evidência atual conjunta com escrita String: docs/regex-string-write-verification.json.
