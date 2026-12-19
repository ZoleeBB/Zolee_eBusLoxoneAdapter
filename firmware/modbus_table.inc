R"TABLE(<div style="overflow-x:auto"><table>
<tr><th>Cím (0-alapú)</th><th>Magyar név</th><th>Funkció</th><th>Típus</th><th>Nyers osztó</th><th>Egység</th></tr>
<tr><td>0</td><td>Előremenő beállítás (H54 = 0)</td><td>04</td><td>S16</td><td>10</td><td>°C</td></tr>
<tr><td>1</td><td>HMV-tároló beállítás</td><td>04</td><td>S16</td><td>10</td><td>°C</td></tr>
<tr><td>2</td><td>Kazán üzemmódja (1 = készenlét, 3 = tél, 5 = nyár)</td><td>04</td><td>U16</td><td>1</td><td>—</td></tr>
<tr><td>3</td><td>Korábbi be/ki kapcsoló (0 = készenlét, 1 = bekapcsolás téli üzemre)</td><td>04</td><td>U16</td><td>1</td><td>—</td></tr>
<tr><td>4</td><td>Tényleges előremenő célhőmérséklet</td><td>04</td><td>S16</td><td>10</td><td>°C</td></tr>
<tr><td>5</td><td>Előremenő hőmérséklet</td><td>04</td><td>S16</td><td>10</td><td>°C</td></tr>
<tr><td>6</td><td>Visszatérő hőmérséklet</td><td>04</td><td>S16</td><td>10</td><td>°C</td></tr>
<tr><td>7</td><td>Külső hőmérséklet</td><td>04</td><td>S16</td><td>10</td><td>°C</td></tr>
<tr><td>8</td><td>HMV-hőmérséklet</td><td>04</td><td>S16</td><td>10</td><td>°C</td></tr>
<tr><td>9</td><td>Tényleges HMV-célhőmérséklet</td><td>04</td><td>S16</td><td>10</td><td>°C</td></tr>
<tr><td>10</td><td>Rendszernyomás</td><td>04</td><td>S16</td><td>100</td><td>bar</td></tr>
<tr><td>11</td><td>Kazán üzemállapot</td><td>04</td><td>U16</td><td>1</td><td>—</td></tr>
<tr><td>12</td><td>Égőállapot</td><td>04</td><td>U16</td><td>1</td><td>—</td></tr>
<tr><td>13</td><td>Égőhiba</td><td>04</td><td>U16</td><td>1</td><td>—</td></tr>
<tr><td>14</td><td>Égő aktív</td><td>04</td><td>U16</td><td>1</td><td>—</td></tr>
<tr><td>15</td><td>Moduláció</td><td>04</td><td>U16</td><td>1</td><td>%</td></tr>
<tr><td>16</td><td>Füstgázhőmérséklet</td><td>04</td><td>S16</td><td>10</td><td>°C</td></tr>
<tr><td>17</td><td>Kazánköri szivattyú aktív</td><td>04</td><td>U16</td><td>1</td><td>—</td></tr>
<tr><td>18</td><td>Kazánköri szivattyú fordulatszáma</td><td>04</td><td>U16</td><td>1</td><td>%</td></tr>
<tr><td>19</td><td>Váltószelep HMV állásban</td><td>04</td><td>U16</td><td>1</td><td>—</td></tr>
<tr><td>20</td><td>Szobatermosztát állapota</td><td>04</td><td>U16</td><td>1</td><td>—</td></tr>
<tr><td>21</td><td>Biztonsági hőkorlátozó rendben</td><td>04</td><td>U16</td><td>1</td><td>—</td></tr>
<tr><td>22</td><td>Égő üzemórái</td><td>04</td><td>U16</td><td>1</td><td>h</td></tr>
<tr><td>23</td><td>Fűtési jelleggörbe</td><td>04</td><td>S16</td><td>100</td><td>—</td></tr>
<tr><td>24</td><td>Fűtési jelleggörbe korrekciója</td><td>04</td><td>S16</td><td>10</td><td>—</td></tr>
<tr><td>25</td><td>Fűtési alsó határ</td><td>04</td><td>U16</td><td>10</td><td>°C</td></tr>
<tr><td>26</td><td>Fűtési felső határ</td><td>04</td><td>U16</td><td>10</td><td>°C</td></tr>
<tr><td>27</td><td>HMV felső határ</td><td>04</td><td>S16</td><td>10</td><td>°C</td></tr>
<tr><td>28</td><td>HMV-konfiguráció (3 = tároló)</td><td>04</td><td>U16</td><td>1</td><td>—</td></tr>
<tr><td>29</td><td>Kazán firmware-verziója</td><td>04</td><td>S16</td><td>100</td><td>—</td></tr>
<tr><td>30–31</td><td>Adapter üzemideje</td><td>04</td><td>U32</td><td>1</td><td>perc</td></tr>
<tr><td>32</td><td>eBUS-kapcsolat aktív</td><td>04</td><td>U16</td><td>1</td><td>—</td></tr>
<tr><td>33</td><td>Érvényes kazánadatok (0–15)</td><td>04</td><td>U16</td><td>1</td><td>—</td></tr>
<tr><td>34</td><td>Érvényes kazánadatok (16–29)</td><td>04</td><td>U16</td><td>1</td><td>—</td></tr>
<tr><td>35</td><td>Legutóbbi kazánparancs eredménye</td><td>04</td><td>U16</td><td>1</td><td>—</td></tr>
<tr><td>1000</td><td>Előremenő célérték</td><td>03 / 06</td><td>U16</td><td>1</td><td>°C</td></tr>
<tr><td>1001</td><td>HMV-tároló célérték</td><td>03 / 06</td><td>U16</td><td>1</td><td>°C</td></tr>
<tr><td>1002</td><td>Kazánprogram</td><td>03 / 06</td><td>U16</td><td>1</td><td>—</td></tr>
<tr><td>1003</td><td>Kazán bekapcsolása téli üzemre</td><td>03 / 06</td><td>U16</td><td>1</td><td>—</td></tr>
<tr><td>1004</td><td>Kijelző aktív</td><td>03 / 06</td><td>U16</td><td>1</td><td>—</td></tr>
</table></div>)TABLE"
