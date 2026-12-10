# Currency — ponto fixo decimal exato

Currency usa um int64 com sinal escalado por 10.000: quatro casas decimais fixas, oito bytes e identidade própria na linguagem. Faixa: -922337203685477.5808 até 922337203685477.5807. O valor inicial é zero. Não é Double binário.

## Centavos e operandos Currency

```vb
Dim Saldo As Currency = (Currency)"1.00"
Dim Debito As Currency = (Currency)"0.90"
Dim Restante As Currency = Saldo - Debito
Dim Centavos As Long = (Long)(Restante * 100) // exatamente 10
Dim Texto As String = Format(Restante, "0,00") // 0,10

Dim Recebidos As Long = 10
Dim Valor As Currency = (Currency)Recebidos / 100 // 0.1000
```

A conta deve operar sobre Currency. Uma expressão feita antes com Double conserva suas regras binárias; atribuí-la posteriormente a Currency apenas converte/arredonda aquele resultado. Também vale a regra existente de divisão inteira: converter os centavos para Currency antes de dividir evita truncamento de Long/Long.

## Operações e arredondamento

- Currency com Currency: +, -, *, / e comparações.
- Inteiros podem participar dessas operações; comparações usam cálculo exato sem overflow de escala. Em aritmética, o inteiro é convertido para a faixa Currency antes da operação.
- Soma/subtração são exatas, com overflow verificado. Multiplicação e divisão usam intermediários inteiros de 128 bits implementados de forma portátil, sem Double e sem extensão __int128 obrigatória.
- Resultados de multiplicação/divisão são arredondados uma única vez para quatro casas, com metades para longe de zero. Por exemplo, 1/3 produz 0.3333. A escala é finita; divisões não representáveis exigem esse arredondamento definido.
- Mistura com Float/Double em operadores/comparações gera erro 13; a conversão precisa ser explícita. Isso evita voltar silenciosamente à aritmética binária.
- + unário, - unário e incremento/decremento preservam Currency. Incremento soma uma unidade monetária, não um centavo. Negar o mínimo gera overflow.
- Bitwise, deslocamentos e Mod não são operadores Currency. Para funções numéricas que exigem Float/Double, faça cast explícito.

## Construção e casts

```vb
Dim A As Currency = 1.00
Dim B As Currency = (Currency)"0.90"
Dim C As Currency = (Currency)Val("R$ 5,66")
```

Atribuição numérica para Currency é aceita: inteiro é escalado exatamente; Float/Double são convertidos por representação decimal curta e arredondados para quatro casas. Texto exige cast explícito. O cast textual segue a gramática numérica estrita já entregue: ponto decimal, sinal, expoente e espaços externos, sem moeda/vírgula/milhares.

Use texto puro ou inteiros para valores grandes/exatos: o cast de texto para Currency não passa por Double. Val continua retornando Double; convertê-lo para Currency não recupera dígitos que já tenham sido perdidos nessa representação, principalmente perto dos limites da faixa.

Mais de quatro casas é arredondado antes da atribuição. Conteúdo inválido gera erro 13; valor/arredondamento fora da faixa gera erro 6. Casts em Const/Optional são avaliados na compilação, com as mesmas regras.

- (Long)/(Integer)/(Short)/(Byte) de Currency truncam em direção a zero usando inteiros, sem Double intermediário, e conferem a faixa do destino.
- (Double)/(Float) de Currency são conversões explícitas para ponto flutuante e podem perder precisão.
- (String)Currency e Watch/Debug.Print usam quatro casas com ponto, como 0.1000. Use Format para apresentação de dinheiro.
- Não há conversão implícita de Currency para Double, número inteiro, Date ou String.

## Format, Any e tipos

Format recebe Currency e utiliza todos os dígitos do inteiro escalado. Formatar o máximo com #.###,0000 produz 922.337.203.685.477,5807. Casas adicionais de apresentação são zeros; reduzir casas usa o arredondamento decimal definido por Format.

VarType retorna vbCurrency (6); TypeName retorna Currency. Parâmetros BASIC Any preservam esse tipo concreto. Acrescente Case vbCurrency ao despachar valores monetários.

ByRef exige o tipo exato Currency. ByVal copia o valor. Variáveis globais, locais, Static, retorno de função, Const/Optional, arrays e campos Type mantêm escala e identidade.

## Binário e DLL

SizeOf(Currency)=8. Arrays são int64 contíguos escalados; Type respeita Pack e alinhamento como Long. WriteBytes/ReadBytes suportam endian sem conversões para Double. Todos os padrões int64 são valores Currency válidos.

Declare ByVal/retorno As Currency usa oito bytes inteiros na ABI Win64 (CY/OLE Currency), e não Double. ByRef passa ponteiro para o int64 escalado, preservando aliases e o armazenamento físico de arrays/campos. Any ByRef em Declare pode apontar para esse armazenamento fixo. Err.LastDllError é capturado no ponto habitual.

## Erros

- 6: overflow em conversão ou operação, inclusive arredondamento além do limite.
- 11: divisão por zero.
- 13: tipo/operador incompatível ou texto numérico inválido.

Falha não atribui um resultado parcial. On Error segue o contrato existente, incluindo preservação do destino na instrução que falha. Operações aritméticas possuem trabalho limitado e parsing textual coopera com Stop/orçamento.

Exemplo executável: examples/Currency_Centavos.spie.

## Validação

Foram aprovadas 3708 verificações específicas, incluindo 2800 casos de aritmética com oráculo independente Python Decimal, produtos com intermediários acima de 64 bits e resultado válido, limites/overflow, arredondamento, acumulação exata de centavos, casts, Const/Optional/Static/ByRef, Format/Any, arrays/Type/endian e ABI nativa CY com aliases/LastDllError. As 43 suítes de regressão passaram.

Na IDE real, Saldo=1.0000 menos Debito=0.9000 produziu Restante=0.1000, Centavos=10 e Exibido=0,10. A conversão de dez centavos retornou 0.1000 e a rotina Any reconheceu vbCurrency=6 e TypeName Currency. F5/F12 e fechamento confirmados. Evidência: docs/currency-verification.json.
