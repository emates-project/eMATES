package jp.ac.u_tokyo.t.q.adventure.mates.mapedit;

public class CombiningLinks {
    public Intsec startNode;
    public Intsec endNode;
    public Intsec[] midNodes;
    public Road[] midLinks;
    public int nLanes;

    public CombiningLinks() {
        startNode = null;
        endNode = null;
        midNodes = new Intsec[0];
        midLinks = new Road[0];
        nLanes = 0;
    }
}
