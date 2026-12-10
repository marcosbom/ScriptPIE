# Format e parâmetros BASIC Any

## Polimorfismo explícito no script

```vb
Function Apresentar(ByVal Valor As Any) As String
    Select Case VarType(Valor)
        Case vbDate
            Return Format(Valor, "dd/mm/yyyy hh:nn")
        Case vbCurrency, vbByte, vbShort, vbInteger, vbLong, vbFloat, vbDouble
            Return Format(Valor, "#.###,00")
        Case Else
            Return TypeName(Valor)
    End Select
End Function
```

Any em parâmetro BASIC aceita um valor escalar de qualquer tipo. Cada chamada vincula o parâmetro ao **tipo concreto recebido**; não há coerção automática para Double nem perda da identidade Date/Float/Byte/Integer. Isso também funciona ao encaminhar Any para outra rotina Any e para valores retornados por funções tipadas.

ByVal copia o valor conforme o contrato de cada tipo (String com COW, Type por valor, objetos por referência compartilhada). ByRef referencia o armazenamento original, com seu tipo concreto. Uma rotina tipada pode receber esse parâmetro e a compatibilidade ByRef é conferida em runtime. O tipo da posição permanece o do argumento dessa chamada: atribuir outro tipo incompatível gera erro 13; Any não cria uma variável Variant reatribuível para qualquer tipo.

Nesta etapa Any BASIC qualifica parâmetros escalares obrigatórios. Variáveis/retornos Any, Optional Any e arrays inteiros Any não fazem parte dessa forma. Arrays continuam usando parâmetros tipados. Any em Declare mantém o contrato de ponteiro ByRef para armazenamento fixo.

VarType(valor) retorna Long. TypeName(valor) retorna String com nome concreto; tipos nativos usam grafia canônica e Type do usuário usa seu nome interno. As consultas avaliam o argumento uma única vez, inclusive índices com chamadas. Parênteses de agrupamento forçam cópia na passagem ByRef conforme o contrato existente.

| Constante | Código | Tipo ScriptPIE |
|---|---:|---|
| vbByte | 17 | Byte8 unsigned |
| vbShort | 16 | Short16 |
| vbInteger | 2 | Integer32 |
| vbLong | 3 | Long64 |
| vbFloat | 4 | Float32 |
| vbDouble | 5 | Double64 |
| vbCurrency | 6 | Ponto fixo decimal64, quatro casas |
| vbDate | 7 | Date/OLE64 |
| vbString | 8 | String |
| vbObject | 9 | Split/Regex, inclusive referência não inicializada |
| vbBoolean | 11 | Boolean |
| vbUserDefinedType | 36 | Type do usuário |

Use as constantes em vez dos números. Os nomes representam os tipos atuais do ScriptPIE, inclusive suas larguras próprias. TypeName distingue Split/Regex e nomes de Type quando VarType representa uma categoria.

## Format(valor, mascara) As String

O primeiro argumento aceita Date ou número (incluindo Currency exato), incluindo quando recebido por Any. Máscara exige String. A operação não altera o valor ou a máscara. Não há parsing implícito de String numérica, formatação de Boolean/objeto ou execução de funções pelo Watch.

### Datas

| Máscara | Campo |
|---|---|
| d / dd | dia sem/com zero |
| m / mm | mês sem/com zero |
| yy / yyyy | ano com 2/4 dígitos |
| h / hh | hora de 24 horas sem/com zero |
| n / nn | minuto sem/com zero |
| s / ss | segundo sem/com zero |
| f / ff / fff | primeiros 1/2/3 dígitos dos milissegundos |

```vb
Format(Data, "dd/mm/yyyy hh:nn")
Format(Data, "yyyy-mm-dd'T'hh:nn:ss.fff")
```

Tokens ignoram caixa. m é sempre mês e n é minuto, sem inferência pelo contexto. Pontuação é literal. Letras literais precisam de aspas simples/duplas na máscara ou escape por barra invertida. Token desconhecido, ddd/mmm e seções em data geram erro 5. Não há nomes de meses/dias dependentes do locale nesta gramática.

### Números

```vb
Format(1234.5, "#.###,00")       // 1.234,50
Format(1234.5, "#,###.00")       // 1,234.50
Format(12.5, "0000.00")         // 0012.50
Format(12.5, "0.##")            // 12.5
Format(0.1265, "0.00%")         // 12.65%
Format(-12.5, "0.00;(0.00);'zero'") // (12.50)
```

0 exige dígito e # não acrescenta zeros extras. O inteiro zero aparece como 0, mesmo com parte inteira só de #. A parte inteira nunca é truncada. Casas fracionárias são limitadas a 30; zeros obrigatórios à direita são preservados e zeros opcionais finais são removidos.

Com ponto e vírgula na máscara, o último separador é decimal e o outro é agrupamento. Grupos depois do primeiro têm três posições. Separador único normalmente é decimal, exceto padrões de agrupamento como #.### ou #,##0 (três posições depois e pelo menos um #). Para três casas opcionais decimais use 0.###. Um marcador decimal final explicita zero casas, como #.###, para inteiros agrupados.

A máscara determina os separadores, sem locale do Windows. Prefixos/sufixos podem ser literais, com aspas ou escapes quando contêm caracteres reservados. Um % não escapado escala por 100. Até três seções, separadas por ; fora de aspas, representam positivo;negativo;zero. Seções vazias suprimem a apresentação daquela categoria. Sem seção negativa, o sinal é automático e é suprimido quando o arredondamento resulta em zero.

Arredondamento decimal é de metades para longe de zero sobre a representação decimal curta do valor: 2.675 com 0.00 produz 2.68. Float usa sua representação de 32 bits; Double sua representação de 64 bits. Inteiros são tratados exatamente, sem intermediário Double, incluindo Long mínimo/máximo.

## Erros e execução

- 5: quantidade de argumentos, máscara inválida ou recurso fora da gramática.
- 13: tipo de valor/máscara incompatível ou vínculo ByRef concreto incompatível.
- 6: número não finito.
- 14: limite de String de 1 MiB de dados.

ANSI/Unicode seguem a opção do programa. Literais da máscara conservam seu texto; conversões não representáveis seguem erro 1005. Trabalho de máscara/agrupamento coopera com Stop e orçamento. On Error pode recuperar falhas de runtime e o destino só recebe o resultado após sucesso. Chamadas Format/VarType/TypeName seguem a regra existente de não participar de Const/Optional.

Exemplo executável: examples/Format_Any.spie. Ajuda, formatação e realce incluem os nomes e constantes.

## Validação

Foram aprovadas 2536 verificações específicas, com oráculo independente Python Decimal para 1200 números repetidos em ANSI/Unicode, máscaras numéricas/de data, Long exato, Float, arredondamento, agrupamento, percentagem, seções, literais, despacho BASIC Any/Select Case, larguras concretas, encaminhamento, aliases e erros. As 42 suítes de regressão passaram.

Na IDE real, Apresentar(ByVal Valor As Any) selecionou Date e número pelo VarType e produziu 31/12/2012 15:05 e 1.234,50. O teste integrado também verificou o Long máximo completo como 9.223.372.036.854.775.807,00. A aba de rotinas foi inspecionada durante a execução; F5/F12 e fechamento foram confirmados. Evidência: docs/format-any-verification.json.
