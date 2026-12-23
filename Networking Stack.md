
### Overview


```mermaid
flowchart TD
    subgraph Clients["Player Computers"]
        P1["Player 1"]
        P2["Player 2"]
        P3["Player 3"]
        P4["Player 4"]
        H["Local Account Helpers"]

        P1 <--> H
        P2 <--> H
        P3 <--> H
        P4 <--> H
    end

    H <-->|TLS · TCP 38121| G

    subgraph Backend["Birch Backend"]
        G["Go Gateway"]
        AUTH["Authentication and Join Tickets"]
        RELAY["Game Traffic Relay"]
        MM["Matchmaking Service"]
        REG["Lobby Registry"]
        ORCH["Server Orchestrator"]

        G --> AUTH
        G <--> RELAY
        AUTH --> MM
        MM <--> REG
        MM -->|Request new lobby| ORCH
        MM -->|Assign destination| RELAY
    end

    AUTH <-->|OAuth| Discord["Discord"]

    subgraph K8S["Kubernetes Cluster"]
        API["Kubernetes API"]
        SCHED["Kubernetes Scheduler"]

        API --> SCHED

        subgraph N1["Worker Node 1 · patelserver"]
            A["Pod 1 · Domination · 24/24"]
            B["Pod 2 · Domination · 12/24"]
            C["Pod 3 · City Roam · 3/5"]
        end

        subgraph N2["Worker Node 2"]
            D["Pod 4 · Attrition · 24/24"]
            E["Pod 5 · Rush · 16/24"]
        end

        SCHED -.-> N1
        SCHED -.-> N2
    end

    ORCH <-->|Create, monitor, delete| API

    RELAY <-->|Game traffic| N1
    RELAY <-->|Game traffic| N2

    N1 -.->|Occupancy and health| REG
    N2 -.->|Occupancy and health| REG

    classDef existing fill:#186647,stroke:#4ade80,color:#fff
    classDef proposed fill:#6941a5,stroke:#c084fc,color:#fff
    classDef kubernetes fill:#2458b8,stroke:#60a5fa,color:#fff

    class G,AUTH,RELAY,H existing
    class MM,REG,ORCH proposed
    class API,SCHED,A,B,C,D,E kubernetes
```


