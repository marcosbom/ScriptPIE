# Date — Double especial e calendário estrito

## Tipo e representação

Date tem identificação própria na linguagem e armazenamento físico de um Double IEEE-754 de 64 bits, compatível com OLE Automation/VB6. Serve para variáveis, parâmetros, retorno, Const/Optional, arrays e campos de Type. SizeOf(Date)=8. O padrão sem inicializador é serial zero: 1899-12-30 00:00:00.

A faixa é 0100-01-01 até 9999-12-31. O calendário é Gregoriano proléptico: ano divisível por 4 é bissexto, exceto séculos não divisíveis por 400. 1900 e 2100 não são bissextos; 2000 e 2400 são. Não se normalizam componentes inválidos: 31/02/9999, 31/04/2012, mês 13, dia zero, hora 24 ou segundo 60 geram erro 5.

O serial conta dias em relação a 30/12/1899; a fração indica horário. Antes da época, OLE usa a fração em valor absoluto: -1.5 representa 1899-12-29 12:00, não 1899-12-28 12:00. -0.5 e +0.5 representam o mesmo horário na data base. Comparações e aritmética de Date usam coordenadas cronológicas e tratam corretamente essas representações.

Date não incorpora fuso horário nem regras DST. Now consulta o relógio local; os demais valores são datas/horários de calendário sem fuso. Somar um dia não é medir segundos decorridos em uma transição de fuso.

## DateTime — texto com ordem obrigatória

```vb
Dim Data As Date
Data = DateTime("12/12/2012 15:15:15", vbDayFirst)
Data = DateTime("12/31/2012 15:15:15", vbMonthFirst)
Data = DateTime("2012-12-31T15:15:15.123", vbYearFirst)
```

| Constante Long | Valor | Ordem |
|---|---:|---|
| vbDayFirst | 0 | dia/mês/ano |
| vbMonthFirst | 1 | mês/dia/ano |
| vbYearFirst | 2 | ano/mês/dia |

Não há ordem inferida do locale, nem argumento de ordem omitido. São as três ordens adotadas nesta entrega; vbYearFirst significa ano/mês/dia. Um ano no texto exige exatamente quatro dígitos; dia/mês aceitam um ou dois. `12/12/12` é erro, sem janela de século automática.

O separador de data pode ser /, - ou ., consistente dentro da data. Não se aceitam nomes de mês, sinais ou espaços entre componentes. Espaços ASCII externos são aceitos. Um espaço (ou T/t) pode separar o horário opcional.

Formas de horário: HH:mm, HH:mm:ss ou HH:mm:ss.fff. Hora/minuto/segundo têm dois dígitos; a fração tem de um a três dígitos, completada à direita para milissegundos. Horário omitido é meia-noite. São inválidos conteúdo residual, NUL, sufixo Z/fuso, fração com mais de três dígitos e quaisquer componentes fora da faixa. Não há truncamento silencioso nem aproveitamento de prefixo como Val.

DateTime aceita String ANSI ou Unicode e examina unidades contadas pelo cabeçalho; não usa strlen nem interpreta datas conforme a configuração do Windows. Tipos incompatíveis geram erro 13; texto, calendário, horário ou ordem fora de 0..2 geram erro 5. Quantidade/omissão de argumentos é diagnosticada em compilação.

## Construção, relógio e componentes

```vb
Dim Data As Date = DateSerial(2012, 12, 12)
Dim Horario As Date = TimeSerial(15, 15, 15)
Dim Completa As Date = Data + Horario
Dim Atual As Date = Now()
Dim Ano As Long = Year(Completa)
```

| Função | Contrato |
|---|---|
| DateSerial(ano, mes, dia) As Date | Componentes inteiros válidos, meia-noite. Sem normalização de ano/mês/dia. |
| TimeSerial(hora, minuto, segundo, Optional milissegundo=0) As Date | Horário na data base 30/12/1899. Faixas 0..23, 0..59, 0..59 e 0..999. |
| Now() As Date | Relógio local de parede no instante da chamada, com milissegundos. Cada chamada consulta novamente; copie para variável para reutilizar a mesma amostra. |
| Year/Month/Day(Date) As Long | Componentes do calendário. |
| Hour/Minute/Second(Date) As Long | Componentes do horário, incluindo seriais OLE negativos. |

O Core aceita DateServices.now injetado e tem fallback C++ portátil. A IDE Windows usa GetLocalTime por serviço do backend. System.Elapsed/Interval continuam monotônicos; Now acompanha ajustes do relógio do sistema.

## Aritmética, casts e apresentação

- Date + número e número + Date somam dias; frações são horários. Date - número subtrai dias.
- Date + Date soma os deslocamentos cronológicos desde a época; permite compor DateSerial + TimeSerial. Date - Date retorna Double com diferença em dias.
- Comparações entre Date são cronológicas; igualdade inclui equivalências OLE da data base. Multiplicação/divisão/bitwise e comparação implícita com número não são operações de calendário.
- `(Double)Data` consulta o serial OLE bruto. Outros casts numéricos explícitos seguem suas regras de faixa/truncamento. `(Date)numero` valida um serial OLE; número inválido, NaN, infinito ou data fora da faixa gera erro 5.
- String não converte diretamente por `(Date)Texto`; use DateTime(Texto, ordem). Atribuições implícitas entre Date e números também não fazem parsing ou conversão silenciosa.
- Watch, Debug.Print e `(String)Data` apresentam ISO `yyyy-mm-dd hh:mm:ss`, com `.fff` quando não zero. Componentes/apresentação arredondam para milissegundos, mantendo o dia dentro da faixa; o Double conserva a precisão física disponível.
- Const e Optional aceitam `(Date)serial` e operações constantes. Chamadas como DateSerial/DateTime/Now seguem a regra atual de não participar de Const/Optional.

ByRef exige exatamente Date; ByVal copia oito bytes de valor. Date e Double têm tipos distintos mesmo com o mesmo layout. As mutações por ByRef, Static e retorno de funções seguem o contrato normal do runtime.

## Binário e DLL

Arrays Date usam Double contíguo de oito bytes por elemento. Campos de Type respeitam Pack e alinhamento como Double. WriteBytes/ReadBytes suportam little/big-endian; ReadBytes valida o candidato antes de alterar o destino.

Declare ByVal As Date usa a ABI Double Win64; retorno As Date recebe um Double OLE e o valida. ByRef As Date passa um ponteiro para oito bytes, preservando aliases reais. Any ByRef pode apontar para o armazenamento fixo Date. O erro Win32 é capturado antes de validar o resultado. Efeitos de uma DLL no armazenamento original seguem as regras já documentadas da interface nativa.

O serviço de calendário não depende de Qt/Windows no Core. Trabalho de parsing coopera com orçamento/Stop; falha não atribui resultado parcial. O tratamento de erros e o rollback de saídas permanecem os normais.

Exemplo executável: examples/Datas.spie. Format para Date/números está entregue; veja FORMAT_ANY.md e examples/Format_Any.spie.

## Validação

Foram aprovadas 23246 verificações específicas: 1800 casos de um oráculo independente Python datetime, anos bissextos em toda a faixa, comparação com OLE Automation do Windows, seriais negativos, milissegundos, parsing ANSI/Unicode com três ordens explícitas, erros, referências/Static/retorno, arrays/Type/endian e DLL Double com aliases/LastDllError. As 41 suítes de regressão passaram.

Na IDE real, as três ordens e DateSerial+TimeSerial produziram a mesma data 2012-12-12 15:15:15; Now atualizou o relógio, somar um dia produziu 2012-12-13, a diferença foi 1 e 31/02/9999 gerou erro 5 preservando D. F5/F12 e fechamento foram confirmados. Evidência: docs/date-verification.json.
