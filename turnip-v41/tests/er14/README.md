# ER14 experimental · Turnip A840

O código da experiência está em [87b8458](https://github.com/erickmendes22/WinlatorComponents/commit/87b8458edf05c5a10bfe606f85fcbbb251b02021) na branch turnip-v41-elden-ring-er8. O controle imediato é a ER13 da execução 62. A referência para estimar o acréscimo sobre o último driver Android é a ER12 da execução 60.

## Alterações

No G-buffer, o IR3 reagrupa três condições booleanas de recorte, de A ou (B ou C) para C ou (A ou B). O caminho é restrito aos shaders selecionados de quatro amostragens ou de três com múltiplas leituras vetoriais, com raiz quadrada no bloco anterior de textura. O compilador não inverte comparações de ponto flutuante. A classificação do caminho crítico usa pesos 30 e 6 para dependências SY e SS nesse perfil. Eles afetam apenas a prioridade de instruções prontas. Não mudam os atrasos obrigatórios, sincronização ou estatísticas do IR3.

Na sombra D16 o compilador elimina duas negações na junção final. Quando apenas um consumidor lê o predicado, !phi(!x, k) equivale a phi(x, !k). O descarte continua no mesmo ponto e os shaders que escrevem profundidade ficam de fora. Ambas as mudanças preservam a precisão, as leituras de textura e os destinos de saída. Não há VRS, alteração de resolução ou modificação do aplicativo.

## Efeito dos passes isolados

| Fragmento | ER13 | Apenas sombras | Apenas reagrupamento | ER14 conjunta |
|---|---:|---:|---:|---:|
| b572822e | 211 / 75 | 211 / 75 | 207 / 75 | 205 / 75 |
| 9c0e8998 | 216 / 51 | 216 / 51 | 213 / 51 | 211 / 49 |
| 4e76b84d | 123 / 69 | 115 / 69 | 123 / 69 | 115 / 69 |

Cada célula mostra instruções IR3 e esperas estimadas SS + SY. A coluna conjunta inclui a nova ordem pós-alocação.

- Em relação à ER13, oito pares do G-buffer e dez de sombras ficaram mais curtos. A soma caiu 127 instruções e duas unidades de espera. Os 252 módulos isolados foram conferidos à parte. Nenhum par ou módulo teve aumento de instruções principais, de esperas ou de registradores, perda de ondas ou novos spills.
- Em relação à ER12, 32 pares ficaram mais curtos. Dois pares do G-buffer tiveram uma instrução a mais no preâmbulo. Em relação à ER8 ainda há cinco pares e três módulos com mais esperas. Não houve aumento da soma de instruções principais e esperas nesses casos.
- A inspeção de 779 chaves encontrou 94 sem destinos de cor. Dessas, 21 já não têm fragment shader. Nos 47 módulos distintos restantes, 45 têm descarte e dois escrevem profundidade, com sobreposição. Apenas 28238adb não apresentou nenhum desses sinais. O log registra sua omissão pelo Daedalus. Os módulos com destinos de cor declaram saídas. A inspeção de declarações não prova ausência de efeitos colaterais. Não há remoção de shader inteiro na ER14.
- O campo discard do log de criação do pipeline pode estar zerado mesmo quando o SPIR-V contém descarte. A decisão usa as operações presentes no código. O log antigo não confirma a ativação dos novos passes no aparelho.

## Projeção

O relatório usa os mesmos pesos e a mesma metodologia documentada em [ER13](../er13/README.md). Foram descartadas cinco janelas de aquecimento da ER12. As 30 seguintes têm em média 5,076 ms com correspondência de formato e par de shaders. Somente a diferença entre variantes compiladas recebe crédito. Metade de exposição é uma hipótese de sensibilidade e não uma medição do aparelho.

| Comparação | Perfil | Exposição de 50% | Exposição de 100% |
|---|---|---:|---:|
| ER14 sobre ER13 | ER12 | 0,0425 ms | 0,0850 ms |
| ER14 sobre ER12 | ER12 | 0,0671 ms | 0,1342 ms |
| ER14 sobre ER8 | ER8 | 0,6094 ms | 1,2188 ms |

Atribuir 100% do tempo ao fragment shader também teria projetado 1,1277 ms para a ER12 sobre a ER8. A média observada anteriormente caiu apenas 0,0381 ms em 27 pares similares, e a mediana das diferenças aumentou 0,039 ms. Esse cenário é otimista demais para autorizar a build. As linhas têm referências diferentes e não são aditivas. Em seis perfis, a projeção central sobre a ER12 variou de 0,060 a 0,067 ms. A estimativa de 1 ms de redução da GPU ativa segue sem sustentação. Esperas da fila, CPU durante o jogo, p99 e imagem final não foram medidos pela bancada.

## Reprodução

Requer os executáveis confiáveis das três referências e da candidata, o cache original e os logs correspondentes. O nome dos binários dos artefatos de Actions ainda é er11_ir3. Use o da execução 60 para ER12, 62 para ER13 e 64 para ER14. O cache e os logs permanecem privados.

```sh
set -eu
T=turnip-v41
D="$T/tests/er14"
python3 -B "$D/test_predicates.py"
python3 -B "$D/test_joint.py"
python3 -B "$T/validation/check.py"
python3 -B "$T/test_performance.py"
"$ER14"
python3 -B "$T/validation/replay.py" "$CACHE" "$ER8" "$ER13" ref13 --previous "$ER12"
python3 -B "$T/validation/replay.py" "$CACHE" "$ER8" "$ER14" ref14 --previous "$ER12"
python3 -B "$T/validation/replay.py" "$CACHE" "$ER8" "$ER14" delta14 --previous "$ER13"
python3 -B "$D/audit.py" "$CACHE" ref13 ref14 "$LOG12"
python3 -B "$T/validation/audit_io.py" "$CACHE" ref14/pairs.csv
python3 -B "$T/tests/er13/report.py" "$CACHE" ref14 "$LOG12"
python3 -B "$T/tests/er13/sensitivity.py" "$CACHE" ref14 "$LOG8" "$LOG12"
python3 -B "$T/tests/er13/compile_cpu.py" "$CACHE" delta14 "$ER13" "$ER14"
python3 -B "$D/ablation.py" "$MESA_ER14" "$BUNDLE_ER14" "$CACHE" delta14
```

O teste de ablação compila quatro vezes os pares alterados. O JSON lista instruções, esperas, preâmbulo, registradores e ondas. As duas extremidades são comparadas aos resultados do replay. A comparação usa tempo de CPU Linux apenas para a ferramenta offline. A lógica de submissão da ER12 permanece intacta.

## G-buffer de cinco alvos

O complemento [b729d3e](https://github.com/erickmendes22/WinlatorComponents/commit/b729d3e5960ef2ca4e6d5ec9b860e591c65307ea) mantém os cinco destinos. A conversão usa a regra de saturação já testada somente nas três saídas normalizadas iniciais e em RG da quarta. O destino RGBA16F permanece intacto. O estado imutável do pipeline é registrado na chave do fragment shader e independe da opção dos três alvos. A otimização exige mapeamento de identidade, ausência de mistura, resolução personalizada e operações lógicas desativadas, uma amostra e o formato exato. No NIR, exige código linear, 12 operações de textura e duas escritas RG com tratamento de NaN. O teste de formato e a compilação offline medem coisas diferentes. O replay não reconstrói todo o estado dinâmico de cada desenho.

| Teste com cinco saídas | Pares mais curtos | Com mais espera | Com mais instruções + espera |
|---|---:|---:|---:|
| Três primeiras saídas, sem filtro | 46 | 32 | 11 |
| 12 operações de textura, sem teste de RG | 3 | 1 | 0 |
| Seleção final | 2 | 0 | 0 |

Nas duas variantes ligadas de 9fe4e040, a contagem passa de 370 para 350 instruções e de 186 para 184 no preâmbulo. As 29 unidades de espera permanecem. Nos 48 módulos isolados, dois ficam menores e nenhum aumenta esperas. Os dois testes exploratórios permitem reproduzir as regressões. Somente a seleção final faz parte do driver.

Usando o perfil ER8, o passe pesa 0,2909 ms. Se todas as ocorrências do par e do formato forem elegíveis, o modelo de 50% atribui mais 0,00729 ms, chegando a **0,61673 ms sobre a ER8**. Nos seis perfis o total condicional vai de 0,600 a 0,646 ms. Com o perfil ER12, o total condicional sobre a própria ER12 é 0,07581 ms. O relatório de liberação exclui esse ganho condicional. O cenário hipotético de zerar as esperas SS/SY dos grupos originais serve para dimensionar o problema. Com os pesos da ER8, seria necessário eliminar 93,1% desse custo restante para atingir 1 ms apenas com espera interna. O teste não remove dependências e não mede esperas de submissão.

Os testes a seguir usam a mesma ordem dos logs em todas as etapas. Para reproduzir os seis perfis, substitua a lista dos dois logs pela lista completa em ordem cronológica. O controle de aparelho usa apenas a dupla ER8 e ER12 com o mesmo perfil do Daedalus e requer NumPy e SciPy.

```sh
python3 -B "$D/control.py" "$LOG8" "$LOG12"
python3 -B "$T/tests/er13/sensitivity.py" "$CACHE" ref14 "$LOG8" "$LOG12" > windows.json
python3 -B "$D/budget.py" "$CACHE" ref14 "$LOG8" "$LOG12" > budget.json
for trial in wide no-rg guarded
do
    python3 -B "$D/five.py" "$MESA_ER14" "$BUNDLE_ER14" "$CACHE" "$LOG8" "$LOG12" --trial "$trial" > "$trial.json"
done
python3 -B "$D/joint.py" windows.json guarded.json budget.json
```

As execuções 62 e 63 registraram 1.549,91 ms e 1.505,09 ms de CPU, respectivamente para ER13 e ER14, no lote de 18 pares, mediana de oito rodadas, com cinco favoráveis à ER14. O teste não inclui o passe de cinco alvos nem estima o uso de CPU durante o jogo.
