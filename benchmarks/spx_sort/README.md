# Benchmark HeapSort: Core, SPI e SPX

Na DELL, a partir da raiz de ScriptPIE e com as bibliotecas Release compiladas:

```text
C:\Python314\python.exe benchmarks\spx_sort\run.py
```

O script compila uma DLL C++ Win64 independente e um executor que usa o Core, `#Include` e o carregador `#Library` do projeto. Os dois são compilados com MinGW e `-O3`. Ele grava a saída em `build/bench-spx-sort/results-dsp-pilot.csv` e não usa a sessão da IDE. O filtro padrão agora usa `dsp.dll`: compare `filtro_core` com o relatório histórico `results-direct.csv` para estimar o impacto do piloto sobre a chamada BASIC existente.

| Caminho | Trabalho incluído na medição |
|---|---|
| `ciclo_vazio` | Só o ciclo do Runtime, como referência de custo fixo. |
| `core` | `HeapSort` no array original do BASIC. |
| `spi` | O mesmo HeapSort em BASIC num include `.spi`, com o array recebido `ByRef`. |
| `spx_residente` | Uma chamada `#Library` à DLL; os dados já estão na memória nativa. O executor prepara e verifica o buffer da DLL fora da medição. |
| `spx_escalares` | Copia o array BASIC para a DLL, ordena e devolve os dados ao array original. O SPX/1 usa uma chamada por elemento em cada direção. |
| `declare_byref` | Uma chamada `Declare` que ordena no próprio array BASIC. |
| `spx_byref` | O mesmo export anterior por `#Library`, via `ByRef`. Nos dois casos o teste verifica que a DLL recebeu o endereço original do array BASIC. |

O algoritmo usa heap máximo e o mesmo método de movimentação nos três caminhos. A cada rodada todos recebem os mesmos valores `Long`, com duplicatas, negativos e inteiros acima de 2^53, e o executor verifica cada saída contra `std::sort`. São 24 ciclos de aquecimento e 400 ciclos medidos por tamanho e caminho, com ordem rotativa e semente fixa. Tempos em microssegundos, mediana e percentil 95. As medições incluem o trabalho do ciclo, mas não a preparação/verificação dos dados, compilação, carregamento inicial de exports, GUI ou espera de FPS.

O orçamento normal do ScriptPIE permanece ativo. Se o SPI ou a ida e volta escalar atingirem o erro 1001 em alguma rodada, a série fica marcada como `limite_1001` e não recebe tempos agregados. `rodada_limite` começa em zero e inclui o aquecimento.

## Objeto: Filter.Update no modo Smooth

As séries `filtro_core`, `filtro_declare` e `filtro_spx` fazem a mesma operação com fator 0,20 e histórico persistente. No CSV, `n` dessas linhas indica atualizações por ciclo. A instância é criada antes de medir. O Core usa `Filter.Update`; os outros dois usam **o mesmo export** `bench_smooth_update`. O Declare passa o handle na chamada, e o runtime repassa o handle diretamente no despacho do método SPX. Preparação e conferência das amostras ficam fora da janela cronometrada. O custo de percorrer os arrays e guardar as saídas BASIC é comum aos três casos. Este teste cobre somente Smooth e não inclui criação, descarte, propriedades nem Watch.

`filtro_spx_lote` faz a mesma sequência numa única chamada ao objeto, com os arrays de entrada e saída passados por referência; não há um loop BASIC por amostra nessa variante. `results-boundaries.csv` é o nome do relatório da versão anterior, com rotina BASIC intermediária, quando disponível.
