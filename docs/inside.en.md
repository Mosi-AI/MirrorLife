# Inside the villa

[Back to MirrorLife](../README.en.md) · [简体中文](inside.md)

The examples describe prototype experiments. Water flow and spill volumes are observations from particular scenes. See the [development guide](../README.en.md#quick-start) for downloadable examples.

## From spring mornings to winter nights

The house and grounds cover about **1,687 m²**. A five-stop lift connects two basement levels, two floors above ground and a rooftop terrace. [Walk through the house in your browser](https://mosi-ai.github.io/MirrorLife/house/).

[![Watch the courtyard change from spring dawn to winter night in 20 seconds](media/preview/seasons-day.webp)](https://mosi-ai.github.io/MirrorLife/media/seasons-day.mp4)

<a id="tour" name="tour"></a>

<details>
<summary><strong>House tour</strong> · 6 areas, 68 viewpoints</summary>

[![One courtyard in spring morning light, at summer noon, at autumn dusk and on a winter night](media/preview/seasons-grid.webp)](media/seasons-grid.webp)

Select an area to see its floor plan and numbered views. Furniture and planting positions are approximate. The room guides are in Chinese.

| Area | Spaces | In motion |
| --- | --- | --- |
| [Garden](house/garden.md) | Lawn, pool and water features | [Seasons](media/seasons-grid.webp) |
| [Ground floor](house/ground.md) | Living and dining rooms, guest suite and laundry | [Living room](house/ground.md#lounge) |
| [Upper floor](house/upper.md) | Bedrooms, study and south gallery | [Bedroom](house/upper.md#suite) · [Study](house/upper.md#study) |
| [Roof](house/roof.md) | Outdoor dining and lookout | — |
| [B1](house/lower.md) | Garage, workshop and utilities | [Utilities](media/utility-motion.webp) |
| [B2](house/deep.md) | Sports, cinema and recreation | [Games](house/deep.md#play) · [Pool](house/deep.md#pool) |

📐 [Drawing A-02 · Plans and south elevation](media/a-02.png) · The footprint is about **240 m²** on the ground floor and **160 m²** upstairs.

</details>

## How does a power cut change the wait for tea?

We estimate that **80%** of the objects in the residential prototype are interactive. Picking up a kettle, filling it, and heating the water are actions a robot can combine to make tea or prepare breakfast.

<table>
  <tr>
    <td width="50%" align="center"><a href="media/kitchen-motion.webp"><img src="media/preview/kitchen-motion.webp" width="100%" alt="Setting the kettle on the stove · 4K"></a></td>
    <td width="50%" align="center"><a href="media/utility-motion.webp"><img src="media/preview/utility-motion.webp" width="100%" alt="Water, power and gas controls · 4K"></a></td>
  </tr>
</table>

During a simulated power outage, the basement booster pump stopped. Water flow dropped from **7.32 to 4.64 litres per minute**. At those rates, the robot waits about **4.7 seconds longer per litre**.



We moved the same cup of coffee **6.4 cm** sideways in the simulation. A slow movement spilled nothing. A quick movement spilled about **24 ml**.

We want people to demonstrate steady wrist movements with motion capture and force-feedback gloves. Researchers could then restore the moment the cup was lifted, swap control policies and compare completion times and spillage.

## How the world runs

The residential prototype runs on **Unreal Engine 5 and C++**. Pixel Streaming 2 and WebRTC let people interact with it in a browser. Our goal is for players and robot training systems to share the same world state and physics.

<details>
<summary>View the five-layer design</summary>

[![The current streaming stack and five planned layers, from user interaction to world state](media/world-architecture.svg)](media/world-architecture.svg)

</details>

<details>
<summary>From planning practice to landing a return</summary>

Each resident will have an independent agent harness. A language model will use long-term memory to plan a practice session. During a rally, a vision-language-action model and a control policy will use visual, tactile and joint observations to adjust footwork and paddle angle. The simulated landing point will give the robot feedback for its next swing.

We plan to describe assets, spatial relationships and physical properties in OpenUSD, then use Newton and NVIDIA Warp to accelerate dynamics and parallel simulation. Each degree of freedom will have a single solver responsible for updating it.

</details>

**You won yesterday’s rally with backspin. Would the same serve still work next week?** You can already play a match in the beta. Our longer-term goal is for the robot to review its mistakes after you leave and invite Qixue downstairs to practise.

<p align="center"><a href="https://mosi-ai.github.io/MirrorLife/media/site/rally.mp4"><img src="media/preview/rally-motion.webp" alt="The robot rally" width="49%"></a> <a href="https://mosi-ai.github.io/MirrorLife/media/piano-motion.webp"><img src="media/preview/piano-motion.webp" alt="The music room" width="49%"></a></p>

Press `Shift + 2` to join Qixue at the piano. [See the R23 character and performance data](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/characters/Qixue.md).

## Roadmap

| Stage | Scope |
| --- | --- |
| Available | Windows villa playtest, browser interaction, a 68-view tour, the standalone SDK and the first development assets. |
| In progress | Object contact, liquids, fabrics, character motion and force-feedback glove design. |
| Next | Shared observation and action interfaces, VR and exoskeleton teleoperation, state restoration and parallel evaluation of robot bodies and control policies. |
| Longer term | Residents continue living while players are offline. Memories, relationships, weather and the flow of supplies shape what happens next. |
