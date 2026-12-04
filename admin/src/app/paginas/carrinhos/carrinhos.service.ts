import { inject, Injectable } from '@angular/core';
import { SupabaseService } from '../../core/supabase.service';
import { Carrinho } from '../../core/tipos';

@Injectable({ providedIn: 'root' })
export class CarrinhosService {
  private readonly db = inject(SupabaseService).db;

  async listar(): Promise<Carrinho[]> {
    const { data, error } = await this.db
      .from('carrinhos')
      .select('id, ultimo_contato, bateria, fw')
      .order('id');
    if (error) throw error;
    return data;
  }
}
