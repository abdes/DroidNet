# Vortex renderer

Start with the question you need to answer:

| Question                                                | Document                                                                                          |
| ------------------------------------------------------- | ------------------------------------------------------------------------------------------------- |
| What does Vortex deliver?                               | [Product requirements](PRD.md)                                                                    |
| How is the renderer organized?                          | [Architecture](ARCHITECTURE.md), [design overview](DESIGN.md), [source layout](PROJECT-LAYOUT.md) |
| What is a subsystem's contract?                         | [Low-level designs](lld/README.md)                                                                |
| What was planned, delivered or deferred?                | [Milestone roadmap](PLAN.md)                                                                      |
| What are the engineering and documentation conventions? | [Engine rules](../../AGENTS.md)                                                                   |

**Current progress:** [Milestone status](STATUS.md). **Unfinished work:**
[Open items](OPEN_ITEMS.md).

Each milestone has a permanent directory under `milestones/`. Its `README.md`
owns scope, task status, acceptance and outcome. Large validation records and
captured evidence live beside it. Technical contracts belong to the LLDs.

A milestone's `README.md` begins with `Status:` and a table of outcome,
remaining work and evidence. Its status is `planned`, `in_progress`,
`landed_needs_validation`, `blocked`, `validated`, `future`, `superseded` or
`removed`; the last three never mean delivered. Unfinished items link to the
open items, and identifiers never change. After an edit, run this from
`projects/Oxygen.Engine`; `--write-status` also updates the milestone status:

```powershell
python tools/vortex/CheckDocumentation.py
```

The exposure package starts at
[Exposure and LightBench](milestones/exposure/README.md).
[VX-GPU-01](milestones/VX-GPU-01/README.md) runs next; the editor extension
[ED-M08](milestones/ED-M08/README.md) resumes after it.
[Capability boundaries](milestones/capabilities.md) distinguish the delivered
baseline from future rendering families. Use the milestone index for current
validation details.
