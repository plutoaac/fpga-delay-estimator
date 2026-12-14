"""Recompute the published aggregates with decimal arithmetic, no input files."""
from decimal import Decimal as D
from statistics import mean


def main():
    public_ms = [53_471, 53_612]
    hidden_ms = [66_828, 96_057, 96_056, 95_161, 95_159]
    public = mean(map(D, public_ms)) / 1000
    hidden = mean(map(D, hidden_ms)) / 1000
    time_score = round(100 - hidden / 18, 2)
    total = D("0.80") * D("98.86") + D("0.15") * time_score + D("0.05") * 100
    dev = mean([D("99.38125557257032"), D("98.97835461519594")])
    if (public, hidden, time_score, round(total, 2), round(dev, 3)) != (
        D("53.5415"), D("89.8522"), D("95.01"), D("98.34"), D("99.180")
    ):
        raise ValueError("aggregate mismatch")
    print(f"Public 1B CPU   {public:.4f} s")
    print(f"Hidden CPU      {hidden:.4f} s")
    print(f"Hidden time     {time_score:.2f} / 100")
    print(f"Hidden total    {total:.2f} / 100")
    print(f"Development     {dev:.3f} / 100 (50:50)")


if __name__ == "__main__":
    main()
