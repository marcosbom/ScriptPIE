# Mahony e Madgwick — fusão de orientação

Os dois objetos mantêm um quaternion unitário em `Double`. Use a instância padrão (`Mahony`, `Madgwick`) ou uma instância `As New` por sensor. Declare a instância como `Public` na Inicialização ou como `Static` no Loop para conservar a orientação entre ciclos.

## API

```vb
Mahony.Update(Gx, Gy, Gz, Ax, Ay, Az, DeltaMs)
Madgwick.Update(Gx, Gy, Gz, Ax, Ay, Az, Mx, My, Mz, DeltaMs)
```

Ambos aceitam as duas formas: **7 argumentos** (IMU, 6 eixos) ou **10 argumentos** (MARG, com magnetômetro). `Update` não retorna valor; consulte as propriedades após a chamada.

| Membro | Significado |
|---|---|
| `Mahony.Kp As Double` | Ganho proporcional não negativo. Padrão `0.5`. |
| `Mahony.Ki As Double` | Ganho integral não negativo. Padrão `0`. Atribuir `0` também zera a correção acumulada. |
| `Madgwick.Beta As Double` | Ganho não negativo da correção por gradiente. Padrão `0.2`. |
| `W`, `X`, `Y`, `Z As Double` | Componentes do quaternion que gira do referencial do sensor para o mundo. `W` é escalar. Somente leitura. |
| `Roll`, `Pitch`, `Yaw As Double` | Ângulos de Euler em **radianos**, rotações Z–Y–X. Use `Degrees()` para exibir em graus. Perto de ±90° de pitch, prefira o quaternion. Somente leitura. |
| `Ready As Boolean`, `Count As Long` | `Ready` indica que houve atualização aceita com intervalo positivo. `Count` conta essas chamadas. Somente leitura. |
| `Reset()` | Volta a `(1, 0, 0, 0)`, limpa o contador e a correção acumulada, preservando os ganhos. |

### Amostras e tempo

- `Gx..Gz`: taxas do giroscópio em **rad/s**. `Ax..Az`: aceleração em **g**, com `(0,0,+1)` no repouso de referência. `Mx..Mz`: campo magnético calibrado e no mesmo referencial; a unidade é livre e a escala é normalizada.
- Todos os vetores usam os mesmos eixos destros. Os filtros não aplicam remapeamento, calibração, dead zone ou conversão de valores HID brutos.
- Passe o intervalo **entre amostras**, de `0` a `1000` ms. `0` é aceito sem mudar a orientação ou o contador. Intervalos maiores que `10` ms são subdivididos em passos iguais; a chamada contabiliza uma amostra. Use `System.DeltaTimer` somente quando houver exatamente uma amostra nova por ciclo.
- Aceleração `(0,0,0)` desativa a correção por vetores nesse passo; o giroscópio continua integrando (com a correção integral já aprendida, no Mahony). Magnetômetro `(0,0,0)` cai para o modo de 6 eixos. Nesse modo o rumo horizontal pode derivar; o acelerômetro só fornece uma referência da vertical. Aceleração linear forte e interferência magnética podem degradar a orientação.
- Valores fora do contrato geram erro `5`, tipos incompatíveis geram `13` e resultado fora da faixa de `Double` gera `6`. Uma atualização inválida ou cancelada não modifica a orientação.

### Bancada

Abra [`Fusao_Orientacao.spie`](../examples/Fusao_Orientacao.spie): o exemplo alimenta os dois objetos com uma rotação sintética de 90° ao redor de Z em um segundo simulado. `YawMahony` e `YawMadgwick` aparecem em graus no Watch. **R** reinicia a simulação.

Referências na DELL: `C:\_Arduino\joy_mpu9250\SensorFusion.h` (algoritmos de 6 e 9 eixos e ganhos padrão) e `C:\_Arduino\Mayflash_Wii3\Filter.h` (`MahonyLite` e convenções para o Wii). No Arduino o intervalo é em segundos; o ScriptPIE recebe milissegundos e converte internamente.
