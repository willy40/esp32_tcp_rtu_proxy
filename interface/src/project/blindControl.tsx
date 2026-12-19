import { KeyboardArrowDown, KeyboardArrowUp } from "@mui/icons-material";
import { Box, Card, CardContent, Grid, IconButton, Typography } from "@mui/material";
import { useRef, useState } from "react";
import { runChannel } from "./api";

interface BlindState {
    isMoving: boolean;
    direction: 'up' | 'down' | null;
}

interface BlindControlProps {
    id: number;
    name: string;
}

const BlindControl = ({ id, name }: BlindControlProps) => {
    var timerRef = useRef<NodeJS.Timeout | null>(null);
    const [blind, setBlind] = useState<BlindState>({
        isMoving: false,
        direction: null
    });

    const handleMoveStart = (direction: 'up' | 'down') => {
        setBlind(
            {
                isMoving: true,
                direction
            }
        );

        // Jeśli timer już działa, nie uruchamiaj kolejnego
        if (timerRef.current) return;

        // Wywołaj od razu
        runChannel({ channel: id, duration: 20, direction });

        // Ustaw timer co 2 sekundy
        timerRef.current = setInterval(() => {
            runChannel({ channel: id, duration: 20, direction });
        }, 1500);
    };

    const handleMoveStop = () => {
        setBlind({
            isMoving: false,
            direction: null
        });

        if (timerRef.current) {
            clearTimeout(timerRef.current);
            timerRef.current = null;
        }
    };

    return (
    <Grid item xs={12} sm={6} md={3} key={id}>
        <Card variant="outlined" sx={{ height: '100%' , borderRadius: 4}}>
            <CardContent sx={{ p: 2, textAlign: 'center' }}>
                <Typography variant="h6" gutterBottom>
                    {name}
                </Typography>
                {/* Przyciski sterowania w układzie pionowym */}
                <Box sx={{ display: 'flex', flexDirection: 'column', alignItems: 'center', gap: 1 }}>
                    <IconButton
                    size="large"
                    color="primary"
                    onMouseDown={() => handleMoveStart('up')}
                    onTouchStart={() => handleMoveStart('up')}
                    onMouseUp={() => handleMoveStop()}
                    //onMouseLeave={() => handleMoveStop()}
                    onTouchEnd={() => handleMoveStop()}
                    sx={{
                        backgroundColor: (blind.isMoving && blind.direction === 'up') ? 'rgba(25, 118, 210, 0.2)' : 'transparent',
                        border: '1px solid #ddd',
                        width: 60,
                        height: 60
                    }}
                    ><KeyboardArrowUp fontSize="large" />
                    </IconButton>
                    <IconButton
                        size="large"
                        color="primary"
                        onMouseDown={() => handleMoveStart('down')}
                        onTouchStart={() => handleMoveStart('down')}
                        onMouseUp={() => handleMoveStop()}
                        //onMouseLeave={() => handleMoveStop()}
                        onTouchEnd={() => handleMoveStop()}
                        sx={{
                            backgroundColor: (blind.isMoving && blind.direction === 'down') ? 'rgba(25, 118, 210, 0.2)' : 'transparent',
                            border: '1px solid #ddd',
                            width: 60,
                            height: 60
                        }}
                    ><KeyboardArrowDown fontSize="large" />
                    </IconButton>
                </Box>

                {/* Status */}
                <Typography
                    variant="caption"
                    textAlign="center"
                    display="block"
                    sx={{ mt: 2, color: blind.isMoving ? 'orange' : 'green' }}
                >{ blind.isMoving ? `Move ${blind.direction}...` : 'Ready' }
                </Typography>
            </CardContent>
        </Card>
    </Grid>
    );
};

export default BlindControl;
