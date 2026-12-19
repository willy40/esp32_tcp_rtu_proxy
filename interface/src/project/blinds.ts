export interface Blind {
  id: number;
  name: string;
  isMoving?: boolean;
  direction?: 'up' | 'down' | null;
}

const blinds:Blind[] = [
  { id: 0, name: "Matrix" },
  { id: 1, name: "Kuchania" },
  { id: 2, name: "Salon 1" },
  { id: 3, name: "Sypialnia 1" },
  { id: 4, name: "Sypialnia 2" },
  { id: 5, name: "Łazienka" },
  { id: 6, name: "Salon 2" },
  { id: 7, name: "Salon 3" },
  { id: 8, name: "Salon 4" }
];

export default blinds;

