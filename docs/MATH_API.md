# Matemática e transformações sem histórico — entrega 6B

Aprovada pelo autor após a entrega temporal: constantes e funções matemáticas, Round com metades para longe de zero e transformações sem histórico. A função de mapeamento chama-se **Map**, com Optional Boolean para limitar. Filtros com histórico foram acrescentados depois, na entrega 6C (FILTERS_API.md); fusão de sensores continua como evolução posterior.

## Regras comuns

- Nomes não diferenciam maiúsculas/minúsculas; o editor aplica a grafia desta documentação.
- Constantes são Double e somente leitura. Podem aparecer em Const, expressões constantes e padrões de parâmetros Optional nas duas abas. Seus nomes não podem ser redeclarados.
- As 25 funções abaixo recebem números escalares e retornam **Double**, inclusive Sq, Round, Floor, Ceil e Trunc. Byte/Short/Integer/Long/Float são promovidos a Double; inteiros acima de 2^53 podem perder precisão nessa promoção.
- Não há conversão implícita de String/Boolean para número. O argumento limitar de Map exige Boolean, não 0/1.
- Todos os argumentos são avaliados uma vez, da esquerda para a direita. Argumentos Optional omitidos não são avaliados. Sub/Function do usuário podem sombrear as funções nativas, conforme a regra já existente.
- Funções são puras: não alteram argumentos, não guardam histórico e não dependem de FPS/relógio. O runtime verifica orçamento/cancelamento antes e depois da operação nativa.
- As chamadas continuam sendo expressões de execução: a regra atual de Const/Optional admite literais, constantes, operadores e casts, mas não chamadas. Por exemplo, `Const Quarto = PI / 4` é válido; inicialize `Dim seno As Double = Sin(Quarto)` para chamar a função.
- Resultado inteiro representado como Double pode ser atribuído a Long se couber. Uma fração exige cast explícito para truncar; os casts mantêm suas regras anteriores.
- Erro **5**: domínio/argumento/quantidade inválidos, inclusive entrada não finita; **6**: resultado fora do Double finito; **13**: tipo incompatível. Tipos conhecidos são verificados ao compilar; fontes sem tipo estático são conferidas na execução. On Error e origem por aba/linha/coluna continuam funcionando.
- Underflow finito pode produzir zero. Trigonometria depende da precisão de ponto flutuante; não há arredondamento ou saturação implícita dos resultados para esconder erros de domínio.

## Constantes

| Nome | Valor/conceito |
| --- | --- |
| PI | 3.141592653589793... |
| HALF_PI | PI / 2 |
| TWO_PI | 2 * PI |
| DEG_TO_RAD | PI / 180 |
| RAD_TO_DEG | 180 / PI |
| EULER | 2.718281828459045... (número e) |

```vb
Const Quarto As Double = PI / 4
Dim seno As Double = Sin(Quarto)
Dim graus As Double = Quarto * RAD_TO_DEG
```

## Funções matemáticas

| Assinatura | Contrato |
| --- | --- |
| Sin(x), Cos(x), Tan(x) | Entrada em radianos |
| Asin(x), Acos(x) | x entre -1 e 1, inclusive; resultado em radianos |
| Atan(x) | Resultado em radianos |
| Atan2(y, x) | Ângulo do vetor (x, y), com quadrante; (0, 0) é erro 5 |
| Sqrt(x) | Raiz quadrada; x >= 0 |
| Pow(base, expoente) | Potência real; base negativa exige expoente inteiro; zero com expoente negativo é erro 5; Pow(0, 0) = 1 |
| Sq(x) | Quadrado real de x, com verificação de overflow |
| Exp(x) | e elevado a x |
| Log(x), Log10(x) | Logaritmos natural e decimal; x > 0 |
| Radians(graus) | Graus para radianos |
| Degrees(radianos) | Radianos para graus |
| Floor(x) | Inteiro mais próximo em direção a -infinito |
| Ceil(x) | Inteiro mais próximo em direção a +infinito |
| Round(x) | Inteiro mais próximo; metades para longe de zero |
| Trunc(x) | Remove a fração, em direção a zero |
| Hypot(x, y) | Magnitude sqrt(x*x + y*y), evitando overflow desnecessário nos quadrados intermediários |

Round aceita um argumento nesta entrega. Exemplos: Round(2.5)=3, Round(-2.5)=-3, Round(2.49)=2, Round(-2.49)=-2. Floor(-1.2)=-2, Ceil(-1.2)=-1 e Trunc(-1.9)=-1. Retornam Double; o arredondamento não é o bancário do VB6.

A tangente perto de PI/2 pode ser um número finito muito grande por causa da aproximação de PI; não se tenta detectar polos por igualdade aproximada. Para ângulos circulares normalizados, use as transformações abaixo.

## Map

```text
Map(valor, entradaMin, entradaMax, saidaMin, saidaMax [, limitar As Boolean = True])
```

```text
t = (valor - entradaMin) / (entradaMax - entradaMin)
resultado = saidaMin + t * (saidaMax - saidaMin)
```

- O cálculo é real mesmo com argumentos inteiros.
- Por padrão, limita o valor às extremidades de entrada antes de mapear.
- False permite extrapolar. A sexta posição vazia também usa True.
- A entrada pode ser crescente ou decrescente; seus limites devem ser diferentes.
- A saída pode ser crescente, decrescente ou constante.
- As extremidades retornam exatamente as extremidades de saída.
- Não é o map inteiro do Arduino: o nome é familiar, mas há promoção real e limitação por padrão, como no range do projeto Wii do autor.

```vb
Dim centro As Double = Map(512, 0, 1024, -1, 1)       // 0
Dim limitado As Double = Map(150, 0, 100, -1, 1)     // 1
Dim livre As Double = Map(150, 0, 100, -1, 1, False) // 2
Dim invertido As Double = Map(25, 100, 0, 0, 1)     // 0.75
```

## Lerp

`Lerp(a, b, t)` calcula `a + t * (b - a)`. t=0 retorna a; t=1 retorna b. Não limita t: valores fora de 0..1 extrapolam. Lerp(10,20,0.25)=12.5; Lerp(10,20,2)=30.

## Wrap e operações angulares

- `Wrap(valor, minimo, maximo)`: intervalo **[minimo, maximo)**. Exige minimo < maximo. Valores negativos e várias voltas são tratados; o máximo volta ao mínimo. Wrap(-10,0,360)=350; Wrap(360,0,360)=0.
- `WrapAngle(angulo)`: radianos no intervalo **[-PI, PI)**. PI e -PI resultam em -PI. Não há parâmetro de unidade; use Radians/Degrees.
- `AngleDelta(origem, destino)`: menor deslocamento angular com sinal, em radianos, equivalente à diferença destino-origem normalizada. No empate de meia volta retorna -PI.

```vb
Dim delta As Double = Degrees(AngleDelta(Radians(179), Radians(-179))) // +2
Dim normal As Double = Degrees(WrapAngle(PI))                         // -180
```

Essas funções não guardam histórico. Para suavização circular por amostra, use `FilterMode.SmoothAngle` com o [objeto Filter](FILTERS_API.md). Map/Lerp/Wrap usam intermediários de precisão ampliada quando disponíveis no compilador; valores finais continuam Double e são verificados antes de retornar.

## Exemplo e verificação

`examples/Matematica.spie` demonstra constantes, seno/cosseno, Atan2, magnitude, arredondamento, mapeamento limitado/livre e passagem angular. Também mostra uma onda de 1 Hz calculada com System.Elapsed. O projeto não gera saídas de teclado/mouse.

A suíte `pie_math_tests` verifica resultados conhecidos, quadrantes, identidades, limites numéricos, domínios, tipos, opcionais, faixas invertidas, invariantes circulares, avaliação única/ordenada, sombreamento e tratamento de erros. O smoke da IDE carrega o exemplo, verifica Watch e os diagnósticos 5/6/13.

Resultado da entrega: 301 verificações matemáticas, 234 de editor/formatação e 15 suítes completas aprovadas. Relatório consolidado em build/verification.json e na distribuição em docs/verification.json.
